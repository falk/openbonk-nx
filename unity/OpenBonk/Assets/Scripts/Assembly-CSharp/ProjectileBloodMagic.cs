using Assets.Scripts.Actors.Enemies;
using Assets.Scripts.Inventory__Items__Pickups.Weapons.Projectiles;
using Assets.Scripts.Inventory__Items__Pickups.Weapons;
using Assets.Scripts.Actors.Player;
using Assets.Scripts.Managers;
using UnityEngine;

public class ProjectileBloodMagic : ProjectileBase
{
	private Enemy target;

	protected override bool TryInit(int projectileIndex)
	{
		target = EnemyTargeting.GetEnemy(tf.position, WeaponUtility.GetWeaponRange(weaponBase), projectileIndex, weaponBase.weaponData.useVision, null);
		if (target == null || MyPlayer.Instance == null || EnemyManager.Instance == null) return false;
		Vector3 offset = Random.insideUnitSphere;
		offset.y = 0f;
		tf.position = target.GetFeetPosition() + offset * (target.meshRadius * 0.4f);
		int count = EnemyTargeting.Query(qh, tf.position, projectileRadius);
		for (int i = 0; i < count; i++)
		{
			Enemy enemy = qh.en[i]; if (enemy.IsDeadOrDyingNextFrame()) continue;
			Vector3 hitDirection = enemy.GetCenterPosition() - MyPlayer.Instance.tf.position;
			enemy.DamageFromPlayerWeapon(WeaponUtility.GetDamageContainer(weaponBase, this, enemy, hitDirection));
			weaponAttack.HitFx(enemy, MyPlayer.Instance.tf.position, GetMovementDirection(), true);
		}
		return true;
	}

	protected override void CheckSpawnCollision()
	{
	}

	protected override Vector3 GetMovementDirection()
	{
		return default(Vector3);
	}

	protected override void MyFixedUpdate()
	{
	}

	protected override void MyUpdate()
	{
		if (target != null && !target.IsDead()) tf.position = target.GetFeetPosition();
	}

	protected override void FindMovementDirection()
	{
	}

	protected override void StepMovement()
	{
	}
}
