using Assets.Scripts.Actors.Enemies;
using System.Collections.Generic;
using Assets.Scripts.Actors.Player;
using Assets.Scripts.Inventory__Items__Pickups.Weapons;
using Assets.Scripts.Inventory__Items__Pickups.Weapons.Projectiles;
using Assets.Scripts.Managers;
using Assets.Scripts.Utility;
using UnityEngine;

public class ProjectileHeroSword : ProjectileBase
{
	public GameObject movingProjectile;
	private Vector3 movingProjectileDir;
	private Vector3 hitboxPos;
	private Quaternion movingProjectileRotation;
	private float movingProjectileDuration = .3f;
	private float startTime;
	public Vector3 colliderOffset = new Vector3(0f, 0f, .5f);
	public float testMultiplier = 1f;
	private float forwardOffset;
	private float upOffset;
	private Vector3 posOffset;
	private float actualProjectileSpeed;
	protected static readonly RaycastHit[] sweepBuffer = new RaycastHit[EnemyManager.maxNumEnemiesPooled + 1];
	private Vector3 movingProjectilePosition;

	protected override bool TryInit(int projectileIndex)
	{
		if (weaponBase == null || weaponBase.weaponData == null || weaponAttack == null || MyPlayer.Instance == null || MyPlayer.Instance.playerRenderer == null || movingProjectile == null) return false;
		var target = EnemyTargeting.GetEnemy(tf.position, WeaponUtility.GetWeaponRange(weaponBase), projectileIndex, weaponBase.weaponData.useVision, null);
		Vector3 shotDirection = MyPlayer.Instance.playerRenderer.transform.forward;
		if (target != null) shotDirection = (target.GetFeetPosition() - MyPlayer.Instance.GetFeetPosition()).normalized;
		Vector3 up = MyPlayer.Instance.playerRenderer.transform.up;
		shotDirection = Vector3.ProjectOnPlane(new Vector3(shotDirection.x, 0f, shotDirection.z), up);
		forwardOffset = weaponBase.weaponData.spawnOffset.z * WeaponUtility.GetAttackSizeMultiplier(weaponBase);
		posOffset = shotDirection * forwardOffset + Vector3.up * weaponBase.weaponData.spawnOffset.y;
		tf.position = MyPlayer.Instance.tf.position + posOffset;
		if (shotDirection != Vector3.zero) tf.rotation = Quaternion.LookRotation(shotDirection, up);
		movingProjectile.transform.SetPositionAndRotation(tf.position, tf.rotation);
		movingProjectilePosition = movingProjectile.transform.position;
		movingProjectileDir = shotDirection;
		movingProjectileRotation = movingProjectile.transform.rotation;
		hitboxPos = tf.position;
		actualProjectileSpeed = (1f + (WeaponUtility.GetAttackSizeMultiplier(weaponBase) - 1f) * .5f) * projectileSpeed;
		startTime = MyTime.time;
		hitEnemies.Clear();
		CheckZone(weaponBase, projectileRadius, weaponAttack.prefabHit);
		return true;
	}

	public void CheckZone(WeaponBase weaponBase, float radius, GameObject hitEffect = null)
	{
		Vector3 offset = tf.right * colliderOffset.x + tf.up * colliderOffset.y + tf.forward * colliderOffset.z;
		Vector3 center = tf.position + offset * WeaponUtility.GetAttackSizeMultiplier(weaponBase);
		int count = EnemyTargeting.Query(qh, center, radius);
		for (int i = 0; i < count; i++) HitOnce(qh.en[i], 1f);
	}

	protected override void MyFixedUpdate()
	{
		if (MyTime.time > startTime + movingProjectileDuration || GameManager.Instance == null) return;
		int count = EnemyTargeting.Query(qh, hitboxPos, projectileRadius);
		for (int i = 0; i < count; i++) HitOnce(qh.en[i], .5f);
		float step = actualProjectileSpeed * MyTime.fixedDeltaTime;
		count = Physics.SphereCastNonAlloc(hitboxPos, projectileRadius, movingProjectileDir.normalized, sweepBuffer, step, GameManager.Instance.whatIsEnemy, QueryTriggerInteraction.Ignore);
		for (int i = 0; i < count; i++) CheckColliderCustom(sweepBuffer[i].collider, .5f);
		hitboxPos += movingProjectileDir * step;
	}

	private void CheckColliderCustom(Collider collider, float damageMultiplier)
	{
		if (EnemyManager.Instance.GetEnemy(collider, out Enemy enemy)) HitOnce(enemy, damageMultiplier);
	}

	private void HitOnce(Enemy enemy, float damageMultiplier)
	{
		if (enemy.IsDeadOrDyingNextFrame() || !hitEnemies.Add(enemy)) return;
		Vector3 direction = (enemy.GetCenterPosition() - MyPlayer.Instance.tf.position).normalized;
		var dc = WeaponUtility.GetDamageContainer(weaponBase, this, enemy, direction);
		dc.damage *= damageMultiplier;
		enemy.DamageFromPlayerWeapon(dc);
		if (weaponAttack.WantsHit()) weaponAttack.ProjectileHit(enemy.collider.ClosestPointOnBounds(tf.position), movingProjectileDir, true, true);
	}

	protected override void MyUpdate()
	{
		if (MyPlayer.Instance != null) tf.position = MyPlayer.Instance.tf.position + posOffset;
		movingProjectilePosition += movingProjectileDir * actualProjectileSpeed * MyTime.deltaTime;
		if (movingProjectile != null) movingProjectile.transform.SetPositionAndRotation(movingProjectilePosition, movingProjectileRotation);
	}
	protected override Vector3 GetMovementDirection() { return tf.forward; }
	private float GetRadius() { return projectileRadius; }
	protected override void StepMovement() { }
	protected override void CheckSpawnCollision() { }
	protected override bool CheckCollision(Collider collider, Vector3 normal) { return false; }
	protected override void FindMovementDirection() { }
}
