using System.Collections.Generic;
using Assets.Scripts.Inventory__Items__Pickups.Weapons.Projectiles;
using Assets.Scripts.Inventory__Items__Pickups.Weapons;
using Assets.Scripts.Actors.Enemies;
using Assets.Scripts.Actors.Player;
using Assets.Scripts.Managers;
using Assets.Scripts.Utility;
using UnityEngine;

public class ProjectileWhirlwind : ProjectileBase
{
	public Rigidbody rb;

	private Dictionary<Enemy, float> enemyHitCooldowns = new Dictionary<Enemy, float>(RefEq<Enemy>.I);

	private float hitCooldown = 0.5f;

	private Vector3 startDirection;

	private float maxSpeed;

	private float speed;

	private float nextCheckDamageTime;

	protected override bool TryInit(int projectileIndex)
	{
		if (MyPlayer.Instance == null || rb == null || weaponBase?.weaponData == null) return false;
		hitEnemies.Clear();
		enemyHitCooldowns.Clear();
		tf.position = MyPlayer.Instance.GetFeetPosition();
		Enemy enemy = EnemyTargeting.GetEnemy(tf.position, WeaponUtility.GetWeaponRange(weaponBase), projectileIndex, weaponBase.weaponData.useVision, null);
		if (enemy == null) return false;
		startDirection = (enemy.GetCenterPosition() - tf.position).normalized;
		if (startDirection.y > 0f) startDirection.y = 0f;
		maxSpeed = projectileSpeed;
		speed = projectileSpeed;
		rb.MovePosition(tf.position);
		return true;
	}

	protected override Vector3 GetMovementDirection()
	{
		return startDirection;
	}

	protected override void MyFixedUpdate()
	{
		CheckRadiusDamage();
	}

	private Vector3 GetRaycastPosition()
	{
		return tf.position + Vector3.up * projectileRadius;
	}

	protected override void StepMovement()
	{
		int count = EnemyTargeting.Query(qh, GetRaycastPosition(), projectileRadius);
		bool hit = false;
		for (int i = 0; i < count; i++)
		{
			if (HitEnemy(qh.en[i])) { hit = true; break; }
		}
		Vector3 movement = GetMovementDirection().normalized;
		if (!hit && Physics.SphereCastNonAlloc(GetRaycastPosition(), projectileRadius, movement, raycastBuffer, projectileSpeed * MyTime.fixedDeltaTime, GameManager.Instance.whatIsProjectileRaycast, QueryTriggerInteraction.Ignore) > 0)
			CheckCollision(raycastBuffer[0].collider, raycastBuffer[0].normal);
		rb.velocity = GetMovementDirection() * speed;
	}

	private void CheckRadiusDamage()
	{
		if (nextCheckDamageTime > MyTime.time) return;
		nextCheckDamageTime = MyTime.time + hitCooldown;
		int count = EnemyTargeting.Query(qh, rb.position, projectileRadius);
		for (int i = 0; i < count; i++) HitEnemy(qh.en[i]);
	}

	protected override bool CheckCollision(Collider collider, Vector3 normal)
	{
		if ((object)collider == null || collider.gameObject.layer != Layers.Enemy) return false;
		EnemyManager.Instance.GetEnemy(collider, out Enemy enemy);
		return HitEnemy(enemy);
	}

	protected override bool HitEnemy(Enemy enemy)
	{
		if ((object)enemy == null || enemy.IsDeadOrDyingNextFrame()) return false;
		if (enemyHitCooldowns.TryGetValue(enemy, out float lastHit) && MyTime.time - lastHit < hitCooldown) return false;
		Vector3 hitDirection = enemy.GetCenterPosition() - MyPlayer.Instance.tf.position;
		hitDirection.y = 0f;
		enemy.DamageFromPlayerWeapon(WeaponUtility.GetDamageContainer(weaponBase, this, enemy, hitDirection));
		if (weaponAttack.WantsHit()) weaponAttack.ProjectileHit(enemy.collider.ClosestPoint(tf.position), GetMovementDirection(), true, true);
		enemyHitCooldowns[enemy] = MyTime.time;
		return true;
	}

	protected override void MyUpdate()
	{
	}

	protected override void FindMovementDirection()
	{
	}
}
