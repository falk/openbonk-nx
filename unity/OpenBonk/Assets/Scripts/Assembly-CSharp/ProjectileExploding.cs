using Assets.Scripts.Inventory__Items__Pickups.Weapons.Projectiles;
using UnityEngine;
using Assets.Scripts.Actors;
using Assets.Scripts.Actors.Enemies;
using Assets.Scripts.Actors.Player;
using Assets.Scripts.Managers;
using Assets.Scripts.Inventory__Items__Pickups.Weapons;
using Assets.Scripts.Objects.Pooling;
using Assets.Scripts.Utility;

public class ProjectileExploding : ProjectileBasic
{
	public float explosionRadius = 5f;

	private float fxCooldown = 0.06f;

	public GameObject explosionEffect;

	private bool exploded;

	protected override bool TryInit(int projectileIndex)
	{
		exploded = false;
		return base.TryInit(projectileIndex);
	}

	protected override bool CheckCollision(Collider collider, Vector3 normal)
	{
		if (exploded || (object)collider == null) return false;
		int layer = collider.gameObject.layer;
		Enemy direct = null;
		if (layer == Layers.Enemy) EnemyManager.Instance.GetEnemy(collider, out direct);
		return Explode(layer, direct);
	}

	protected override bool CollideEnemy(Enemy enemy)
	{
		return Explode(Layers.Enemy, enemy);
	}

	private bool Explode(int layer, Enemy direct)
	{
		if (exploded || (GameManager.Instance.whatIsProjectileRaycast.value & (1 << layer)) == 0) return false;
		exploded = true;
		Hitscan(direct);
		ProjectileDone();
		EWeapon weapon = weaponBase.weaponData.eWeapon;
		if (!FxUtility.weaponCooldowns.ContainsKey(weapon)) FxUtility.weaponCooldowns.Add(weapon, 0f);
		if (MyTime.time > FxUtility.weaponCooldowns[weapon])
		{
			FxUtility.weaponCooldowns[weapon] = MyTime.time + fxCooldown;
			if (PoolManager.Instance != null)
			{
				GameObject effect = PoolManager.Instance.GetProjectileDoneFx(weapon, explosionEffect);
				if (effect != null) effect.transform.position = tf.position;
			}
		}
		return true;
	}

	private void Hitscan(Enemy direct)
	{
		Vector3 origin = tf.position;
		int count = EnemyTargeting.Query(qh, origin, explosionRadius * WeaponUtility.GetAttackSizeMultiplier(weaponBase));
		Vector3 playerPos = MyPlayer.Instance.tf.position;
		bool first = true;
		int fxCount = 0;
		for (int i = 0; i < count; i++)
		{
			Enemy enemy = qh.en[i];
			if (enemy.IsDeadOrDyingNextFrame()) continue;
			Vector3 center = enemy.GetCenterPosition();
			Vector3 direction = (center - playerPos).normalized;
			DamageContainer dc = WeaponUtility.GetDamageContainer(weaponBase, this, enemy, direction);
			if ((object)direct != null && (object)direct != (object)enemy) dc.damage *= 0.75f;
			enemy.DamageFromPlayerWeapon(dc);
			if (fxCount < 4)
			{
				if (weaponAttack.WantsHit()) weaponAttack.ProjectileHit(fxCount == 0 ? enemy.collider.ClosestPoint(origin) : center, dc.direction, true, first);
				fxCount++;
			}
			first = false;
		}
	}
}
