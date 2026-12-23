using System.Collections.Generic;
using Assets.Scripts.Actors.Enemies;
using Assets.Scripts.Inventory__Items__Pickups.Weapons.Attacks;
using Assets.Scripts.Inventory.Stats;
using Assets.Scripts.Menu.Shop;
using Assets.Scripts.Utility;
using Assets.Scripts.Managers;
using UnityEngine;

namespace Assets.Scripts.Inventory__Items__Pickups.Weapons.Projectiles
{
	public abstract class ProjectileBase : MonoBehaviour
	{
		public WeaponBase weaponBase;

		public float damageMultiplier = 1f;

		protected WeaponAttack weaponAttack;

		public float projectileRadius = 0.5f;

		private float baseProjectileRadius;

		public Vector3 direction;

		public int bounces;

		public int maxBounces;

		protected bool timedOut;

		protected float expirationTime;

		protected float projectileSpeed;

		[System.NonSerialized] public Transform tf;

		[System.NonSerialized] public GameObject go;

		// True from Set until ProjectileDone; replaces asking the engine for the active state.
		protected bool live;

		// Only the first hit is ever used, so let PhysX stop there.
		protected static readonly RaycastHit[] raycastBuffer = new RaycastHit[1];

		protected static readonly EnemyHits qh = new EnemyHits();

		protected Enemy lastHitEnemy;

		protected readonly HashSet<Enemy> hitEnemies = new HashSet<Enemy>(RefEq<Enemy>.I);

		public void Set(WeaponBase weaponBase, WeaponAttack weaponAttack, int projectileIndex)
		{
			if ((object)tf == null)
			{
				tf = transform;
				go = gameObject;
			}
			live = true;
			if (baseProjectileRadius <= 0f) baseProjectileRadius = projectileRadius;
			bounces = 0;
			maxBounces = (int)weaponBase.GetValue(EStat.ProjectileBounces) + (int)PlayerStats.GetStat(EStat.ProjectileBounces);
			timedOut = false;
			lastHitEnemy = null;
			if (hitEnemies.Count != 0) hitEnemies.Clear();
			this.damageMultiplier = weaponAttack.damageMultiplier;
			this.weaponBase = weaponBase;
			this.weaponAttack = weaponAttack;
			expirationTime = MyTime.time + WeaponUtility.GetDuration(weaponBase);
			projectileSpeed = weaponBase.GetValue(EStat.ProjectileSpeedMultiplier) * PlayerStats.GetStat(EStat.ProjectileSpeedMultiplier);
			projectileRadius = baseProjectileRadius * weaponAttack.GetSize();
			if (TryInit(projectileIndex))
			{
				weaponAttack.SuccessfullySpawnedProjectile(this);
				CheckSpawnCollision();
			}
			else ProjectileDone();
		}

		protected float GetDuration()
		{
			return WeaponUtility.GetDuration(weaponBase);
		}

		protected abstract bool TryInit(int projectileIndex);

		private void FixedUpdate()
		{
			if (MyTime.paused) return;
			MyFixedUpdate();
			StepMovement();
			CheckTimeout();
		}

		protected virtual void CheckSpawnCollision()
		{
			if (EnemyTargeting.Query(qh, tf.position, projectileRadius) > 0) CollideEnemy(qh.en[0]);
		}

		protected abstract Vector3 GetMovementDirection();

		protected virtual void StepMovement()
		{
			Vector3 pos = tf.position;
			int count = EnemyTargeting.Query(qh, pos, projectileRadius);
			bool hit = false;
			for (int i = 0; i < count; i++)
			{
				if (CollideEnemy(qh.en[i])) { hit = true; break; }
			}
			if (hit)
			{
				if (!live) return;
				pos = tf.position;
			}
			Vector3 movement = GetMovementDirection().normalized;
			if (!hit && Physics.SphereCastNonAlloc(pos, projectileRadius, movement, raycastBuffer, projectileSpeed, GameManager.Instance.whatIsProjectileRaycast, QueryTriggerInteraction.Ignore) > 0)
			{
				CheckCollision(raycastBuffer[0].collider, raycastBuffer[0].normal);
				if (!live) return;
				pos = tf.position;
			}
			tf.position = pos + movement * projectileSpeed;
		}

		private void Update()
		{
			if (!MyTime.paused) MyUpdate();
		}

		private void CheckTimeout()
		{
			if (MyTime.time >= expirationTime && live && !timedOut)
			{
				timedOut = true;
				ProjectileDone();
			}
		}

		protected void ProjectileDone()
		{
			if (!live) return;
			live = false;
			weaponAttack.ProjectileDone(this);
		}

		protected abstract void MyFixedUpdate();

		protected abstract void MyUpdate();

		// An enemy found by a radius query: no layer or dictionary lookup needed.
		protected virtual bool CollideEnemy(Enemy enemy)
		{
			return HitEnemy(enemy);
		}

		protected virtual bool CheckCollision(Collider collider, Vector3 normal)
		{
			int layer = collider.gameObject.layer;
			if (layer == Layers.Ground || layer == Layers.Object)
			{
				HitOther(collider, normal);
				return true;
			}
			if (layer != Layers.Enemy) return false;
			EnemyManager.Instance.GetEnemy(collider, out Enemy enemy);
			return HitEnemy(enemy);
		}

		protected virtual bool HitEnemy(Enemy enemy)
		{
			if ((object)enemy == null || (object)enemy == (object)lastHitEnemy || enemy.IsDeadOrDyingNextFrame() || (hitEnemies.Count != 0 && hitEnemies.Contains(enemy))) return false;
			lastHitEnemy = enemy;
			enemy.DamageFromPlayerWeapon(WeaponUtility.GetDamageContainer(weaponBase, this, enemy, GetMovementDirection().normalized));
			if (enemy.IsDead()) lastHitEnemy = null;
			if (weaponAttack.WantsHit()) weaponAttack.ProjectileHit(enemy.collider.ClosestPoint(tf.position), GetMovementDirection(), true, true);
			if (bounces++ >= maxBounces)
			{
				ProjectileDone();
				return true;
			}
			WeaponData data = weaponBase.weaponData;
			if (data.amplificationMode == EAmplificationMode.Pierce) hitEnemies.Add(enemy);
			else if (data.amplificationMode == EAmplificationMode.Bounce && data.canBounce)
			{
				FindMovementDirection();
				if (direction == Vector3.zero) ProjectileDone();
			}
			return true;
		}

		protected abstract void FindMovementDirection();

		protected virtual void HitOther(Collider collider, Vector3 normal)
		{
			if (weaponAttack.WantsHit()) weaponAttack.ProjectileHit(collider.ClosestPointOnBounds(tf.position), GetMovementDirection(), false, true);
			if (!weaponBase.weaponData.canBounce || bounces++ >= maxBounces)
			{
				ProjectileDone();
				return;
			}
			Vector3 movement = GetMovementDirection();
			tf.position -= movement * projectileSpeed;
			if (normal == Vector3.zero && Physics.Raycast(tf.position, movement.normalized, out RaycastHit hit, 999f, GameManager.Instance.whatIsProjectileRaycast)) normal = hit.normal;
			if (normal != Vector3.zero) direction = Vector3.Reflect(movement, normal);
			else tf.position += movement * projectileSpeed;
		}
	}
}
