using Assets.Scripts.Actors.Enemies;
using System.Collections.Generic;
using Assets.Scripts.Inventory__Items__Pickups.Weapons.Projectiles;
using Assets.Scripts.Inventory__Items__Pickups.Weapons;
using Assets.Scripts.Actors.Player;
using Assets.Scripts.Managers;
using Assets.Scripts.Utility;
using UnityEngine;

public class ProjectileBanana : ProjectileBase
{
	public Transform renderer;

	public TrailRenderer trailRenderer;

	private float trailStartWidth;

	private Vector3 startDirection;

	private Vector3 movementVelocity;

	private Dictionary<Enemy, float> enemyHitCooldowns = new Dictionary<Enemy, float>(RefEq<Enemy>.I);

	private float hitCooldown = 0.24f;

	private float readyToCollectTime;

	private float sqrCollectDistance;

	private float maxSpeed;

	private float returnTime;

	private Vector3 dirToPlayer;

	public Rigidbody rb;

	private float nextCheckDamageTime;

	private static Dictionary<Enemy, int> numTimesEnemiesHitThisTick = new Dictionary<Enemy, int>(RefEq<Enemy>.I);

	private static bool hasDamage;

	private static float damageThisTick;

	private float distToPlayer;

	private bool isCloseToPlayer;

	protected override bool TryInit(int projectileIndex)
	{
		if (trailRenderer != null)
		{
			if (trailStartWidth <= 0f) trailStartWidth = trailRenderer.startWidth;
			trailRenderer.Clear();
			trailRenderer.startWidth = trailStartWidth * WeaponUtility.GetAttackSizeMultiplier(weaponBase);
		}
		readyToCollectTime = MyTime.time + 0.5f;
		hitEnemies.Clear();
		enemyHitCooldowns.Clear();
		var enemy = EnemyTargeting.GetEnemy(tf.position, WeaponUtility.GetWeaponRange(weaponBase), projectileIndex, weaponBase.weaponData.useVision, null);
		if (enemy == null) return false;
		startDirection = (enemy.GetCenterPosition() - tf.position).normalized;
		returnTime = 0f;
		maxSpeed = projectileSpeed * 55f;
		movementVelocity = startDirection * maxSpeed;
		rb.MovePosition(tf.position);
		sqrCollectDistance = projectileRadius * projectileRadius * 0.25f;
		return true;
	}

	protected override Vector3 GetMovementDirection()
	{
		return movementVelocity;
	}

	protected override void MyFixedUpdate()
	{
		CheckHitPlayer();
		CheckRadiusDamage();
		dirToPlayer = (MyPlayer.Instance.tf.position - tf.position).normalized;
		returnTime = Mathf.Clamp01(returnTime + MyTime.fixedDeltaTime * 0.7f);
		movementVelocity = Vector3.Lerp(startDirection, dirToPlayer, returnTime) * maxSpeed;
	}

	protected override void StepMovement()
	{
		int count = EnemyTargeting.Query(qh, tf.position, projectileRadius);
		for (int i = 0; i < count; i++) HitEnemy(qh.en[i]);
		Vector3 direction = movementVelocity.normalized;
		if (IsUsingSphereCast() && Physics.SphereCast(tf.position, projectileRadius, direction, out RaycastHit hit, projectileSpeed * MyTime.fixedDeltaTime, GameManager.Instance.whatIsProjectileRaycast))
			CheckCollision(hit.collider, hit.normal);
		rb.velocity = movementVelocity;
	}

	private bool IsUsingSphereCast()
	{
		return WeaponUtility.GetAttackQuantity(weaponBase) < 7 || WeaponUtility.GetAttackSizeMultiplier(weaponBase) < 2.5f;
	}

	private void CheckRadiusDamage()
	{
		if (MyTime.time < nextCheckDamageTime) return;
		nextCheckDamageTime = MyTime.time + hitCooldown;
		int count = EnemyTargeting.Query(qh, tf.position, projectileRadius);
		for (int i = 0; i < count; i++)
		{
			Enemy enemy = qh.en[i];
			if (enemyHitCooldowns.TryGetValue(enemy, out float lastHit) && MyTime.time - lastHit < hitCooldown) continue;
			numTimesEnemiesHitThisTick.TryGetValue(enemy, out int hits);
			numTimesEnemiesHitThisTick[enemy] = hits + 1;
			hasDamage = true;
		}
	}

	private void LateUpdate()
	{
		TryPopDamage();
	}

	private void TryPopDamage()
	{
		if (!hasDamage) return;
		hasDamage = false;
		int effects = 0;
		Vector3 playerPosition = MyPlayer.Instance.tf.position;
		foreach (var pair in numTimesEnemiesHitThisTick)
		{
			Enemy enemy = pair.Key;
			if (enemy.IsDeadOrDyingNextFrame()) continue;
			Vector3 direction = enemy.GetCenterPosition() - playerPosition;
			direction.y = 0f;
			var dc = WeaponUtility.GetDamageContainer(weaponBase, this, enemy, -dirToPlayer);
			dc.damage *= pair.Value;
			enemy.DamageFromPlayerWeapon(dc);
			damageThisTick += dc.damage;
			enemyHitCooldowns[enemy] = MyTime.time;
			if (effects <= 4)
				EffectManager.Instance.HitFx(enemy, tf.position, direction, weaponBase.weaponData.eWeapon, effects == 0);
			effects++;
		}
		numTimesEnemiesHitThisTick.Clear();
	}

	private void CheckHitPlayer()
	{
		if (MyTime.time < readyToCollectTime) return;
		distToPlayer = (MyPlayer.Instance.tf.position - tf.position).sqrMagnitude;
		if (distToPlayer < sqrCollectDistance) ProjectileDone();
	}

	protected override bool CheckCollision(Collider collider, Vector3 normal)
	{
		if (collider.gameObject.layer != Layers.Enemy) return false;
		EnemyManager.Instance.GetEnemy(collider, out Enemy enemy);
		return HitEnemy(enemy);
	}

	protected override bool HitEnemy(Enemy enemy)
	{
		if ((object)enemy == null || enemy.IsDeadOrDyingNextFrame()) return false;
		if (enemyHitCooldowns.TryGetValue(enemy, out float lastHit) && MyTime.time - lastHit < hitCooldown) return false;
		var dc = WeaponUtility.GetDamageContainer(weaponBase, this, enemy, -dirToPlayer);
		enemy.DamageFromPlayerWeapon(dc);
		damageThisTick += dc.damage;
		if (weaponAttack.WantsHit()) weaponAttack.ProjectileHit(enemy.collider.ClosestPoint(tf.position), GetMovementDirection(), true, true);
		enemyHitCooldowns[enemy] = MyTime.time;
		return true;
	}

	protected override void MyUpdate()
	{
		renderer.Rotate(Vector3.up, Time.deltaTime * 1200f, Space.Self);
	}

	protected override void FindMovementDirection()
	{
	}
}
