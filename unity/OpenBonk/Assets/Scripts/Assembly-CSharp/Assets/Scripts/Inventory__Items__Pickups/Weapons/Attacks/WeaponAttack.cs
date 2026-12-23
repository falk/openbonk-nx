using System;
using System.Collections;
using System.Collections.Generic;
using System.Diagnostics;
using System.Runtime.CompilerServices;
using Assets.Scripts.Actors.Player;
using Assets.Scripts.Inventory__Items__Pickups.Weapons.Projectiles;
using UnityEngine;
using Assets.Scripts.Utility;
using Assets.Scripts.Objects.Pooling;

namespace Assets.Scripts.Inventory__Items__Pickups.Weapons.Attacks
{
	public class WeaponAttack : MonoBehaviour
	{
		[CompilerGenerated]
		private sealed class _003CStartAttack_003Ed__22 : IEnumerator<object>, IEnumerator, IDisposable
		{
			private int _003C_003E1__state;

			private object _003C_003E2__current;

			public WeaponAttack _003C_003E4__this;

			private float _003Ctimer_003E5__2;

			private int _003Cquantity_003E5__3;

			private float _003CburstInterval_003E5__4;

			private int _003Ci_003E5__5;

			object IEnumerator<object>.Current
			{
				[DebuggerHidden]
				get
				{
					return null;
				}
			}

			object IEnumerator.Current
			{
				[DebuggerHidden]
				get
				{
					return null;
				}
			}

			[DebuggerHidden]
			public _003CStartAttack_003Ed__22(int _003C_003E1__state)
			{
			}

			[DebuggerHidden]
			void IDisposable.Dispose()
			{
			}

			private bool MoveNext()
			{
				return false;
			}

			bool IEnumerator.MoveNext()
			{
				//ILSpy generated this explicit interface implementation from .override directive in MoveNext
				return this.MoveNext();
			}

			[DebuggerHidden]
			void IEnumerator.Reset()
			{
			}
		}

		public GameObject prefabProjectile;

		public GameObject prefabMuzzle;

		public GameObject prefabHit;

		public WeaponBase weaponBase;

		protected MyPlayer player;

		private bool attackDone;

		public float projectileSizeMultiplier = 1f;

		public Action A_SpawnedProjectile;

		public static Action<ProjectileBase> A_SpawnedProjectileSuccessfully;

		private float expirationTime;

		private bool isAttacking;

		private int maxNumProjectilesWithoutInterval = 80;

		private float timer;

		private int attackQuantity;

		private int attackQuantityCurrent;

		private float burstInterval;

		private static readonly WaitForEndOfFrame waitEndOfFrame;

		private EnemyScanContainer lastCheckSphere = new EnemyScanContainer(Vector3.zero, -1f, -1f);

		private EnemyScanContainer reuseContainer = new EnemyScanContainer(Vector3.zero, -1f, -1f);

		public bool lastWasSkip;

		private float muzzleCooldown = 0.1f;

		private AttackMuzzle muzzle;

		public float damageMultiplier = 1f;

		private Transform tf;

		private GameObject prefabScaleOf;

		private Vector3 prefabScale;

		private Transform muzzleTf;

		private GameObject muzzleObject;

		public void SetAttack(WeaponBase weaponBase, MyPlayer player, float damageMultiplier = 1f)
		{
			if ((object)tf == null) tf = transform;
			attackDone = false;
			this.damageMultiplier = damageMultiplier;
			this.weaponBase = weaponBase;
			this.player = player;
			StartAttackNoCoroutine();
		}

		private void StartAttackNoCoroutine()
		{
			isAttacking = true;
			attackQuantityCurrent = 0;
			attackQuantity = WeaponUtility.GetAttackQuantity(weaponBase);
			burstInterval = WeaponUtility.GetBurstInterval(weaponBase);
			timer = burstInterval;
			if (muzzle != null) muzzle.Set(attackQuantity, burstInterval);
		}

		private void FixedUpdate()
		{
			FixedUpdateAttack();
		}

		private void FixedUpdateAttack()
		{
			if (!isAttacking || attackQuantityCurrent >= attackQuantity) return;
			timer += MyTime.fixedDeltaTime;
			if (burstInterval <= 0f)
			{
				while (attackQuantityCurrent < attackQuantity && attackQuantityCurrent < maxNumProjectilesWithoutInterval)
				{
					SpawnProjectile(attackQuantityCurrent);
					attackQuantityCurrent++;
				}
			}
			else if (timer >= burstInterval)
			{
				timer = 0f;
				SpawnProjectile(attackQuantityCurrent);
				attackQuantityCurrent++;
			}
			if (attackQuantityCurrent >= attackQuantity || (burstInterval <= 0f && attackQuantityCurrent >= maxNumProjectilesWithoutInterval)) StopAttackNoCoroutine();
		}

		private void StopAttackNoCoroutine()
		{
			isAttacking = false;
			attackDone = true;
			expirationTime = MyTime.time + WeaponUtility.GetDuration(weaponBase) + 0.5f;
		}

		[IteratorStateMachine(typeof(_003CStartAttack_003Ed__22))]
		private IEnumerator StartAttack()
		{
			return null;
		}

		protected virtual void SpawnProjectile(int projectileIndex)
		{
			WeaponData data = weaponBase.weaponData;
			if (data.onlySpawnWhenCloseEnemies)
			{
				Vector3 from = tf.position;
				float range = WeaponUtility.GetWeaponRange(weaponBase);
				reuseContainer.Set(from, MyTime.time, range);
				if (reuseContainer.IsEqual(lastCheckSphere))
				{
					if (lastWasSkip) return;
				}
				else
				{
					lastCheckSphere.Set(from, MyTime.time, range);
					lastWasSkip = !EnemyTargeting.Any(from, range);
					if (lastWasSkip) return;
				}
			}
			ProjectileBase projectile = PoolManager.Instance.GetProjectile(this);
			if ((object)projectile == null) return;
			if ((object)prefabScaleOf != (object)prefabProjectile)
			{
				prefabScaleOf = prefabProjectile;
				prefabScale = prefabProjectile.transform.localScale;
			}
			Transform t = projectile.transform;
			t.localScale = prefabScale * GetSize();
			Vector3 at = player.tf.position;
			at.y += data.spawnOffset.y;
			t.SetPositionAndRotation(at, player.playerMovement.playerCam.rotation);
			projectile.Set(weaponBase, this, projectileIndex);
			A_SpawnedProjectile?.Invoke();
		}

		public float GetSize()
		{
			return WeaponUtility.GetAttackSizeMultiplier(weaponBase) * projectileSizeMultiplier - projectileSizeMultiplier + 1f;
		}

		public void ProjectileDone(ProjectileBase projectile)
		{
			PoolManager.Instance.ReturnProjectile(this, projectile.go);
		}

		// False when a hit effect would be dropped anyway, so the caller can skip working out where it goes.
		public bool WantsHit()
		{
			return (object)prefabHit != null && EffectManager.Instance.HitBudget();
		}

		public void HitFx(Assets.Scripts.Actors.Enemies.Enemy enemy, Vector3 from, Vector3 moveDir, bool useSfx)
		{
			if (WantsHit()) ProjectileHit(enemy.collider.ClosestPoint(from), moveDir, true, useSfx);
		}

		public void ProjectileHit(Vector3 hitPos, Vector3 moveDir, bool hitEnemy, bool useSfx)
		{
			if ((object)prefabHit == null) return;
			EffectManager.Instance.EnemyHitEffect(hitPos, moveDir, hitEnemy, weaponBase.weaponData.eWeapon, prefabHit, useSfx);
		}

		public void SuccessfullySpawnedProjectile(ProjectileBase projectile)
		{
			if ((object)prefabMuzzle != null)
			{
				EWeapon weapon = weaponBase.weaponData.eWeapon;
				if (!FxUtility.muzzleCooldowns.TryGetValue(weapon, out float readyAt) || MyTime.time >= readyAt)
				{
					FxUtility.muzzleCooldowns[weapon] = MyTime.time + muzzleCooldown;
					if (muzzle != null)
					{
						if (!muzzleObject.activeSelf) muzzleObject.SetActive(true);
						projectile.tf.GetPositionAndRotation(out Vector3 p, out Quaternion q);
						muzzleTf.SetPositionAndRotation(p, q);
					}
					else
					{
						muzzle = Instantiate(prefabMuzzle, projectile.transform.position, projectile.transform.rotation).GetComponent<AttackMuzzle>();
						muzzleTf = muzzle.transform;
						muzzleObject = muzzle.gameObject;
						muzzle.Set(WeaponUtility.GetAttackQuantity(weaponBase), WeaponUtility.GetBurstInterval(weaponBase));
					}
					muzzle.Play();
				}
			}
			A_SpawnedProjectileSuccessfully?.Invoke(projectile);
		}

		private void Update()
		{
			if (attackDone && MyTime.time >= expirationTime) AttackTimeout();
		}

		private void AttackTimeout()
		{
			attackDone = false;
			if (muzzle != null) muzzleObject.SetActive(false);
			PoolManager.Instance.ReturnAttack(this);
		}

	}
}
