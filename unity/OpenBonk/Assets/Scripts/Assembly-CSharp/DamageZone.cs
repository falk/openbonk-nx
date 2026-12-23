using Assets.Scripts.Inventory__Items__Pickups.Weapons;
using Assets.Scripts.Actors.Enemies;
using Assets.Scripts.Managers;
using Assets.Scripts.Utility;
using UnityEngine;

public class DamageZone : MonoBehaviour
{
	private static readonly EnemyHits qh = new EnemyHits();

	private WeaponBase weaponBase;

	public float cooldown;

	public TrailRenderer trailRenderer;

	public float defaultRadius;

	private float radius;

	private float nextCheckDamageTime;

	public void Set(WeaponBase weaponBase)
	{
		this.weaponBase = weaponBase;
		UpdateSize();
	}

	private void UpdateSize()
	{
		float multiplier = WeaponUtility.GetAttackSizeMultiplier(weaponBase);
		radius = defaultRadius * multiplier;
		transform.localScale = Vector3.one * multiplier;
		if (trailRenderer != null) trailRenderer.startWidth = multiplier;
	}

	private void FixedUpdate()
	{
		if (nextCheckDamageTime > MyTime.time) return;
		nextCheckDamageTime = MyTime.time + cooldown;
		Vector3 origin = transform.position;
		int count = EnemyTargeting.Query(qh, origin, radius);
		for (int i = 0; i < count; i++)
		{
			Enemy enemy = qh.en[i]; if (enemy.IsDeadOrDyingNextFrame()) continue;
			Vector3 direction = (enemy.GetCenterPosition() - origin).normalized;
			enemy.DamageFromPlayerWeapon(WeaponUtility.GetDamageContainer(weaponBase, null, enemy, direction));
			EffectManager.Instance.HitFx(enemy, origin, direction, weaponBase.weaponData.eWeapon, i == 0);
		}
	}

	private void OnDrawGizmosSelected()
	{
	}
}
