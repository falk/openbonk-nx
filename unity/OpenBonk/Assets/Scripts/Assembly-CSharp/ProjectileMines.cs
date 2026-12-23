using Assets.Scripts.Actors.Enemies;
using Assets.Scripts.Inventory__Items__Pickups.Weapons.Projectiles;
using Assets.Scripts.Inventory__Items__Pickups.Weapons;
using Assets.Scripts.Actors.Player;
using Assets.Scripts.Managers;
using Assets.Scripts.Objects.Pooling;
using Assets.Scripts.Utility;
using UnityEngine;

public class ProjectileMines : ProjectileBase
{
	public Rigidbody rb;

	private float checkInterval = 0.5f;

	private float nextCheckTime;

	private float checkRadius = 2f;

	private float scaleInTime = 0.5f;

	private float spawnedAtTime;

	private float scaleMultiplier;

	protected override bool TryInit(int projectileIndex)
	{
		if (rb == null || MyPlayer.Instance == null) return false;
		spawnedAtTime = MyTime.time;
		tf.localScale = Vector3.zero;
		scaleMultiplier = Mathf.Clamp(1f + (WeaponUtility.GetAttackSizeMultiplier(weaponBase) - 1f) * 0.3f, 1f, 3f);
		checkRadius = 2f * scaleMultiplier;
		rb.MovePosition(MyPlayer.Instance.tf.position);
		return true;
	}

	private void Update()
	{
		if (tf.localScale.x >= scaleMultiplier) return;
		float progress = Mathf.Clamp01((MyTime.time - spawnedAtTime) / scaleInTime);
		tf.localScale = Vector3.one * (scaleMultiplier * UnityEngine.UIElements.Experimental.Easing.OutQuad(progress));
	}

	protected override void MyFixedUpdate()
	{
		if (MyTime.time < spawnedAtTime + scaleInTime || MyTime.time < nextCheckTime) return;
		nextCheckTime = MyTime.time + checkInterval;
		int count = EnemyTargeting.Query(qh, tf.position, checkRadius);
		for (int i = 0; i < count; i++)
		{
			if (!qh.en[i].IsDeadOrDyingNextFrame()) { Explode(); return; }
		}
	}

	private void Explode()
	{
		int count = EnemyTargeting.Query(qh, tf.position, projectileRadius);
		for (int i = 0; i < count; i++)
		{
			Enemy enemy = qh.en[i];
			if (enemy.IsDeadOrDyingNextFrame()) continue;
			Vector3 direction = (enemy.GetCenterPosition() - MyPlayer.Instance.tf.position).normalized;
			enemy.DamageFromPlayerWeapon(WeaponUtility.GetDamageContainer(weaponBase, this, enemy, direction));
			if (weaponAttack.WantsHit()) weaponAttack.ProjectileHit(enemy.collider.ClosestPoint(tf.position), GetMovementDirection(), true, true);
		}
		if (PoolManager.Instance != null && PoolManager.Instance.explosionPool != null)
		{
			GameObject effect = PoolManager.Instance.explosionPool.Get();
			if (effect != null) { effect.transform.position = tf.position; effect.transform.localScale = Vector3.one * projectileRadius; }
		}
		ProjectileDone();
	}

	private void Timeout()
	{
	}

	protected override void CheckSpawnCollision()
	{
	}

	protected override Vector3 GetMovementDirection()
	{
		return default(Vector3);
	}

	protected override void MyUpdate()
	{
	}

	protected override void FindMovementDirection()
	{
	}

	protected override void StepMovement()
	{
	}
}
