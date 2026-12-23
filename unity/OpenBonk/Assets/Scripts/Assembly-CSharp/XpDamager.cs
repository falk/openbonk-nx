using Assets.Scripts.Actors.Enemies;
using System.Collections.Generic;
using Assets.Scripts.Actors;
using Assets.Scripts.Actors.Player;
using Assets.Scripts.Inventory__Items__Pickups.Items;
using Assets.Scripts.Inventory__Items__Pickups.Items.ItemImplementations;
using Assets.Scripts.Inventory__Items__Pickups.Weapons;
using Assets.Scripts.Managers;
using Assets.Scripts.Menu.Shop;
using Assets.Scripts.Objects.Pooling;
using Assets.Scripts.Utility;
using UnityEngine;

public class XpDamager : MonoBehaviour
{
	public Pickup pickup;

	private bool isEnabled;

	private float damage;

	private float radius = .4f;

	private Vector3 dir;

	private static readonly RaycastHit[] _hits = new RaycastHit[EnemyManager.maxNumEnemiesPooled];

	private Vector3 lastPos;

	private Dictionary<Enemy, float> enemyHitCooldowns;
	private Transform tf;

	private float hitCooldown = .2f;

	private static string damageSource = EItem.ShatteredWisdom.ToString();

	private static DamageContainer reuseDc = new DamageContainer(1f, damageSource);

	private void OnEnable() => Arm();

	// Only runs while Shattered Wisdom is held. Pickup calls this on every pool reuse,
	// because OnEnable does not run again once this component switched itself off.
	internal void Arm()
	{
		var player = MyPlayer.Instance;
		isEnabled = player != null && player.inventory != null && player.inventory.itemInventory != null && player.inventory.itemInventory.items.ContainsKey(EItem.ShatteredWisdom);
		if (isEnabled && pickup != null) OnValueUpdated(pickup.GetValue());
		if (enabled != isEnabled) enabled = isEnabled;
	}

	private void Awake()
	{
		tf = transform;
		if (pickup != null) { pickup.A_ValueUpdated += OnValueUpdated; pickup.damager = this; }
	}

	private void OnDestroy()
	{
		if (pickup != null) pickup.A_ValueUpdated -= OnValueUpdated;
	}

	private void OnValueUpdated(int value)
	{
		if (isEnabled) damage = pickup.GetValue() * ItemShatteredWisdom.GetDamage();
	}

	private void FixedUpdate()
	{
		if (isEnabled) StepMovement();
	}

	protected virtual void StepMovement()
	{
		Vector3 pos = tf.position;
		dir = pos - lastPos;
		lastPos = pos;
		if (GameManager.Instance == null) return;
		float length = dir.magnitude;
		int count = Physics.SphereCastNonAlloc(pos, radius, dir.normalized, _hits, length, GameManager.Instance.whatIsEnemy);
		for (int i = 0; i < count; i++) HitEnemy(_hits[i].collider, pos);
	}

	private void HitEnemy(Collider collider, Vector3 pos)
	{
		if (EnemyManager.Instance == null || !EnemyManager.Instance.GetEnemy(collider, out var enemy) || enemy == null) return;
		enemyHitCooldowns ??= new Dictionary<Enemy, float>(RefEq<Enemy>.I);
		if (enemyHitCooldowns.TryGetValue(enemy, out float lastHit) && MyTime.time - lastHit < hitCooldown) return;
		enemyHitCooldowns[enemy] = MyTime.time;
		reuseDc = WeaponUtility.GetDamageContainer(reuseDc, damage, ItemShatteredWisdom.procCoefficient, damageSource, dir, enemy);
		enemy.DamageFromPlayerOther(reuseDc);
		if (EffectManager.Instance != null && PoolManager.Instance != null)
			EffectManager.Instance.EnemyHitEffect(pos, dir, true, (EWeapon)(-1), null, true);
	}
}
