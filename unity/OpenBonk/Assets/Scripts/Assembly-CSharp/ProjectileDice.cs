using Assets.Scripts.Actors.Enemies;
using System;
using Assets.Scripts.Inventory__Items__Pickups.Weapons.Projectiles;
using Assets.Scripts.Inventory__Items__Pickups.Weapons;
using Assets.Scripts.Actors.Player;
using Assets.Scripts.Managers;
using Assets.Scripts.Menu.Shop;
using Assets.Scripts.Objects.Pooling;
using Assets.Scripts.Utility;
using Assets.Scripts.Game.Combat;
using UnityEngine;

public class ProjectileDice : ProjectileBasic
{
	public float explosionRadius = 5f;

	public GameObject diceFx;

	public GameObject diceFx6;

	public RotateObjectRandomly rotator;

	private float fxCooldown = 0.06f;

	private float maxScale = 2.5f;

	private int diceRoll;

	public static Action A_RollSix;

	private string explosionFxName = "diceFx";

	private string explosionFxName6 = "diceFx6";

	protected override bool TryInit(int projectileIndex)
	{
		currentTarget = null;
		var target = EnemyTargeting.GetEnemy(tf.position, WeaponUtility.GetWeaponRange(weaponBase), projectileIndex, weaponBase.weaponData.useVision, null);
		if (target == null) return false;
		direction = (target.GetCenterPosition() - tf.position).normalized;
		if (rotator != null) rotator.FindNewRotation();
		diceRoll = global::Utility.MyRandom.random.Next(1, 7);
		if (tf.localScale.x > maxScale) tf.localScale = Vector3.one * maxScale;
		return true;
	}

	protected override bool CheckCollision(Collider collider, Vector3 normal)
	{
		return (object)collider != null && Explode(collider.gameObject.layer);
	}

	protected override bool CollideEnemy(Enemy enemy)
	{
		return Explode(Layers.Enemy);
	}

	private bool Explode(int layer)
	{
		if ((GameManager.Instance.whatIsProjectileRaycast.value & (1 << layer)) == 0) return false;
		Hitscan();
		ProjectileDone();
		return true;
	}

	private void Hitscan()
	{
		float damage = diceRoll + weaponBase.GetValue(EStat.DamageMultiplier);
		float radius = explosionRadius * WeaponUtility.GetAttackSizeMultiplier(weaponBase);
		int count = EnemyTargeting.Query(qh, tf.position, radius);
		bool firstHit = true;
		for (int i = 0; i < count; i++)
		{
			Enemy enemy = qh.en[i]; if (enemy.IsDeadOrDyingNextFrame()) continue;
			Vector3 hitDirection = (enemy.GetCenterPosition() - MyPlayer.Instance.tf.position).normalized;
			var damageContainer = WeaponUtility.GetDamageContainer(weaponBase, null, enemy, hitDirection, damage);
			damageContainer.element = EElement.Neutral;
			enemy.DamageFromPlayerWeapon(damageContainer);
			weaponAttack.HitFx(enemy, tf.position, damageContainer.direction, firstHit);
			firstHit = false;
		}
		EWeapon weapon = weaponBase.weaponData.eWeapon;
		if (!FxUtility.weaponCooldowns.ContainsKey(weapon)) FxUtility.weaponCooldowns.Add(weapon, 0f);
		if (MyTime.time > FxUtility.weaponCooldowns[weapon])
		{
			FxUtility.weaponCooldowns[weapon] = MyTime.time + fxCooldown;
			if (PoolManager.Instance != null)
			{
				GameObject effect = PoolManager.Instance.GetProjectileDoneFx(diceRoll == 6 ? explosionFxName6 : explosionFxName, diceRoll == 6 ? diceFx6 : diceFx);
				if (effect != null) effect.transform.position = tf.position;
			}
		}
		if (diceRoll == 6) A_RollSix?.Invoke();
	}
}
