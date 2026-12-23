using System;
using System.Collections.Generic;
using Assets.Scripts.Actors.Enemies;
using Assets.Scripts.Managers;
using Assets.Scripts.Utility;
using Assets.Scripts.Actors.Player;
using UnityEngine;

namespace Assets.Scripts.Inventory__Items__Pickups.Weapons
{
	// Result of a query, owned by one class of attack so nested queries cannot overwrite it.
	public sealed class EnemyHits
	{
		public readonly Enemy[] en = new Enemy[EnemyManager.maxNumEnemiesPooled + 1];
	}

	[Unity.IL2CPP.CompilerServices.Il2CppSetOption(Unity.IL2CPP.CompilerServices.Option.ArrayBoundsChecks, false)]
	public static class EnemyTargeting
	{
		private static readonly Enemy[] enemyEnt = new Enemy[EnemyManager.maxNumEnemiesPooled + 1];

		private static readonly float[] scores = new float[EnemyManager.maxNumEnemiesPooled + 1];

		private static readonly Vector3[] offsets = new Vector3[EnemyManager.maxNumEnemiesPooled + 1];

		private static int currentBufferCount;

		private static Collider[] enemyBuffer = new Collider[EnemyManager.maxNumEnemiesPooled + 1];

		private static RaycastHit[] losBuf = new RaycastHit[1];

		private static EnemyScanContainer currentBufferContainer = new EnemyScanContainer(Vector3.one * -9999f, -9999f, -1f);

		private static readonly Dictionary<Type, Collider[]> buffers = new Dictionary<Type, Collider[]>();

		private static readonly object nullType = typeof(object);
#if OPENBONK_SWITCH
		[System.Runtime.InteropServices.DllImport("libc")]
		private static extern int ob_enemy_sphere_query(int tick, float cx, float cy, float cz, float radius, int[] outIdx, int maxOut);

		private static readonly int[] switchQueryIdx = new int[EnemyManager.maxNumEnemiesPooled + 1];
#endif

		public static void Init()
		{
			GameManager.A_RunStarted += Reset;
		}

		public static void Cleanup()
		{
			GameManager.A_RunStarted -= Reset;
		}

		private static void Reset()
		{
			buffers.Clear();
			currentBufferCount = 0;
			currentBufferContainer.Set(Vector3.one * -9999f, -9999f, -1f);
		}

		public static int GetEnemiesInRadiusSafe(object owner, Vector3 pos, float range, out Collider[] buffer)
		{
			int count = GetEnemiesInRadius(pos, range, out Collider[] enemies);
			Type ownerType = (owner ?? nullType).GetType();
			if (!buffers.TryGetValue(ownerType, out buffer))
			{
				buffer = new Collider[EnemyManager.maxNumEnemiesPooled + 1];
				buffers[ownerType] = buffer;
			}
			if (count > 0) Array.Copy(enemies, buffer, count);
			return count;
		}

		public static int Query(EnemyHits into, Vector3 pos, float range)
		{
			int count = GetEnemiesInRadius(pos, range, out _);
			Enemy[] from = enemyEnt, to = into.en;
			int kept = 0;
			for (int i = 0; i < count; i++)
			{
				Enemy e = from[i];
				if ((object)e != null) to[kept++] = e;
			}
			return kept;
		}

		public static bool Any(Vector3 pos, float range)
		{
			return GetEnemiesInRadius(pos, range, out _) != 0;
		}

		public static Enemy GetEnemy(Vector3 position, float range, int projectileIndex, bool useVision, GameObject exceptObject)
		{
			float ratio = SaveManager.Instance.config.cfGameSettings.random_enemy_targeting;
			int count = GetEnemiesInRadius(position, range, out _);
			return ShouldPickRandom(projectileIndex, ratio)
				? GetRandomEnemy(count, position, useVision, exceptObject)
				: GetTargetedEnemy(count, position, useVision, exceptObject);
		}

		public static Enemy GetRandomEnemyInRadius(Vector3 position, float range, bool useVision, GameObject exceptObject)
		{
			int count = GetEnemiesInRadius(position, range, out _);
			return GetRandomEnemy(count, position, useVision, exceptObject);
		}

		private static int GetEnemiesInRadius(Vector3 position, float range, out Collider[] enemies)
		{
			if (!currentBufferContainer.IsEqual(position, MyTime.time, range))
			{
				int count = -1;
#if OPENBONK_SWITCH
				var manager = EnemyManager.Instance;
				if (manager != null)
				{
					int q = ob_enemy_sphere_query(MyTime.tick, position.x, position.y, position.z, range, switchQueryIdx, enemyBuffer.Length);
					if (q >= 0)
					{
						var buf = manager.UpdateBuffer;
						int bufCount = buf.Count;
						count = 0;
						for (int i = 0; i < q; i++)
						{
							int idx = switchQueryIdx[i];
							if ((uint)idx < (uint)bufCount)
							{
								Enemy e = buf[idx];
								if (e.colliderOn)
								{
									enemyEnt[count] = e;
									enemyBuffer[count++] = e.collider;
								}
							}
						}
					}
				}
#endif
				if (count < 0)
				{
					count = Physics.OverlapSphereNonAlloc(position, range, enemyBuffer, GameManager.Instance.whatIsEnemy, QueryTriggerInteraction.Ignore);
					var known = EnemyManager.Instance.collidersToEnemies;
					for (int i = 0; i < count; i++)
					{
						known.TryGetValue(enemyBuffer[i], out Enemy e);
						enemyEnt[i] = e;
					}
				}
				currentBufferCount = count;
				currentBufferContainer.Set(position, MyTime.time, range);
			}
			enemies = enemyBuffer;
			return currentBufferCount;
		}

		private static Enemy GetTargetedEnemy(int count, Vector3 pos, bool useVision, GameObject exceptObject)
		{
			return SaveManager.Instance.config.cfGameSettings.enemy_targeting_mode == 0
				? GetSmartEnemy(count, pos, useVision, exceptObject)
				: GetClosestEnemy(count, pos, useVision, exceptObject);
		}

		// Scores everything first and tests line of sight from the best candidate down, so
		// only enemies that beat the final pick cost a raycast.
		private static Enemy GetSmartEnemy(int count, Vector3 pos, bool useVision, GameObject exceptObject)
		{
			if (count == 0) return null;
			Vector3 facing = MyPlayer.Instance.playerRenderer.transform.forward.normalized;
			for (int i = 0; i < count; i++)
			{
				scores[i] = float.NegativeInfinity;
				Enemy enemy = enemyEnt[i];
				if ((object)enemy == null || (object)enemy.colliderObject == (object)exceptObject || enemy.IsDeadOrDyingNextFrame()) continue;
				Vector3 offset = enemy.GetCenterPosition() - pos;
				offsets[i] = offset;
				float distanceSquared = offset.sqrMagnitude;
				if (distanceSquared < 0.001f) continue;
				float distance = Mathf.Sqrt(distanceSquared);
				float facingScore = Mathf.Max(0f, (offset.x * facing.x + offset.y * facing.y + offset.z * facing.z) / distance);
				float score = 1f / (distance + 1f) + facingScore * 0.2f;
				if (distance < 6f && facingScore < 0.2f) score += 2f;
				if (enemy.IsBoss()) score += 0.5f;
				scores[i] = score;
			}
			return BestVisible(count, pos, useVision);
		}

		private static Enemy BestVisible(int count, Vector3 pos, bool useVision)
		{
			int obstructionMask = useVision ? GameManager.Instance.whatIsProjectileObstruction.value : 0;
			while (true)
			{
				int best = -1;
				float bestScore = float.NegativeInfinity;
				for (int i = 0; i < count; i++)
				{
					float s = scores[i];
					if (s > bestScore)
					{
						bestScore = s;
						best = i;
					}
				}
				if (best < 0) return null;
				if (!useVision) return enemyEnt[best];
				Vector3 offset = offsets[best];
				float distance = offset.magnitude;
				if (distance >= 0.001f && !Physics.Raycast(pos, offset / distance, distance, obstructionMask, QueryTriggerInteraction.Ignore)) return enemyEnt[best];
				scores[best] = float.NegativeInfinity;
			}
		}

		private static Enemy GetClosestEnemy(int count, Vector3 pos, bool useVision, GameObject exceptObject)
		{
			if (count == 0) return null;
			for (int i = 0; i < count; i++)
			{
				scores[i] = float.NegativeInfinity;
				Enemy enemy = enemyEnt[i];
				if ((object)enemy == null || (object)enemy.colliderObject == (object)exceptObject || enemy.IsDeadOrDyingNextFrame()) continue;
				Vector3 offset = enemy.GetCenterPosition() - pos;
				offsets[i] = offset;
				scores[i] = -offset.sqrMagnitude;
			}
			return BestVisible(count, pos, useVision);
		}

		private static Enemy GetRandomEnemy(int count, Vector3 pos, bool useVision, GameObject exceptObject)
		{
			if (count == 0) return null;
			int obstructionMask = useVision ? GameManager.Instance.whatIsProjectileObstruction.value : 0;
			int start = UnityEngine.Random.Range(0, count);
			for (int i = 0; i < count; i++)
			{
				int at = start + i;
				if (at >= count) at -= count;
				Enemy enemy = enemyEnt[at];
				if ((object)enemy == null || (object)enemy.colliderObject == (object)exceptObject || enemy.IsDeadOrDyingNextFrame()) continue;
				if (useVision)
				{
					Vector3 offset = enemy.GetCenterPosition() - pos;
					float distance = offset.magnitude;
					if (distance < 0.001f || Physics.Raycast(pos, offset / distance, distance, obstructionMask, QueryTriggerInteraction.Ignore)) continue;
				}
				return enemy;
			}
			return null;
		}

		private static bool ShouldPickRandom(int idx, float ratio)
		{
			if (idx <= 0) return false;
			ratio = Mathf.Clamp01(ratio);
			return ratio >= 1f || (ratio > 0f && Mathf.Floor((idx + 1) * ratio) > Mathf.Floor(idx * ratio));
		}
	}
}
