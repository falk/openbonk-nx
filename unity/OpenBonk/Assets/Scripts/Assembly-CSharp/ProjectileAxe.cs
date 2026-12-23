using Assets.Scripts.Actors.Enemies;
using System.Collections.Generic;
using Assets.Scripts.Actors.Player;
using Assets.Scripts.Inventory__Items__Pickups.Weapons;
using Assets.Scripts.Inventory__Items__Pickups.Weapons.Projectiles;
using Assets.Scripts.Managers;
using Assets.Scripts.Utility;
using UnityEngine;

public class ProjectileAxe : ProjectileBase
{
	public float collisionCooldown = 0.25f;

	public TrailRenderer trailRenderer;

	private float forwardOffset;

	private float upOffset;

	public RandomSfx sfx;

	public GameObject sfxLoop;

	private Vector3 pushDir;

	private static readonly RaycastHit[] _raycastHitBuffer = new RaycastHit[1];

	private Vector3 desiredPosition;

	private Vector3 startPosition;

	private float moveTime = 0.3f;

	private float nextCheckDamageTime;

	private static Dictionary<Enemy, int> numTimesEnemiesHitThisTick = new Dictionary<Enemy, int>(RefEq<Enemy>.I);

	private static bool hasDamage;

	private static float damageThisTick;

	private float moveTimer;

	protected override bool TryInit(int projectileIndex)
	{
		if (trailRenderer != null)
		{
			trailRenderer.Clear();
			trailRenderer.startWidth = 0.25f * WeaponUtility.GetAttackSizeMultiplier(weaponBase);
		}
		if (projectileIndex == 0)
		{
			if (sfx != null) sfx.Play();
			if (sfxLoop != null) sfxLoop.SetActive(true);
		}
		if (MyPlayer.Instance == null || MyPlayer.Instance.playerRenderer == null) return false;
		Vector3 spread = Quaternion.Euler(0f, GetAngle(projectileIndex, WeaponUtility.GetAttackQuantity(weaponBase)), 0f) * Vector3.forward;
		tf.SetParent(MyPlayer.Instance.playerRenderer.transform);
		tf.localRotation = Quaternion.LookRotation(spread);
		tf.SetParent(null);
		forwardOffset = 3.4f + projectileRadius * 1.1f;
		tf.position = MyPlayer.Instance.tf.position;
		desiredPosition = tf.position + tf.forward * forwardOffset;
		moveTimer = 0f;
		startPosition = tf.position;
		nextCheckDamageTime = 0f;
		if (GameManager.Instance != null && Physics.RaycastNonAlloc(tf.position, tf.forward, _raycastHitBuffer, forwardOffset, GameManager.Instance.whatIsGroundAndObjects, QueryTriggerInteraction.Ignore) > 0)
			desiredPosition = _raycastHitBuffer[0].point - tf.forward * projectileRadius;
		numTimesEnemiesHitThisTick.Clear();
		return true;
	}

	private float GetAngle(int projectileIndex, int maxIndex)
	{
		if (maxIndex < 2) return 0f;
		float spread = Mathf.Clamp(maxIndex * 12, 0, 348);
		return Mathf.Lerp(-spread, spread, Mathf.Clamp01((float)projectileIndex / (maxIndex - 1)));
	}

	protected override Vector3 GetMovementDirection()
	{
		return tf.forward;
	}

	protected override void MyFixedUpdate()
	{
		CheckDamage();
	}

	private void LateUpdate()
	{
		TryPopDamage();
	}

	private void CheckDamage()
	{
		if (nextCheckDamageTime > MyTime.time) return;
		nextCheckDamageTime = MyTime.time + collisionCooldown;
		Vector3 position = moveTimer < 1f ? Vector3.Lerp(startPosition, desiredPosition, UnityEngine.UIElements.Experimental.Easing.InOutCirc(moveTimer)) : tf.position;
		int count = EnemyTargeting.Query(qh, position, projectileRadius);
		for (int i = 0; i < count; i++)
		{
			Enemy enemy = qh.en[i];
			numTimesEnemiesHitThisTick.TryGetValue(enemy, out int hits);
			numTimesEnemiesHitThisTick[enemy] = hits + 1;
			hasDamage = true;
		}
	}

	private void TryPopDamage()
	{
		if (!hasDamage) return;
		hasDamage = false;
		int effectIndex = 0;
		Vector3 playerPosition = MyPlayer.Instance.tf.position;
		foreach (var entry in numTimesEnemiesHitThisTick)
		{
			Enemy enemy = entry.Key;
			if (enemy.IsDeadOrDyingNextFrame()) continue;
			Vector3 direction = enemy.GetCenterPosition() - playerPosition;
			direction.y = 0f;
			var damage = WeaponUtility.GetDamageContainer(weaponBase, null, enemy, direction);
			damage.damage *= entry.Value;
			enemy.DamageFromPlayerWeapon(damage);
			damageThisTick += damage.damage;
			if (effectIndex < 5) EffectManager.Instance.HitFx(enemy, tf.position, direction, weaponBase.weaponData.eWeapon, effectIndex == 0);
			effectIndex++;
		}
		numTimesEnemiesHitThisTick.Clear();
	}

	protected override void MyUpdate()
	{
		if (moveTimer >= 1f) return;
		moveTimer = Mathf.Min(1f, moveTimer + MyTime.deltaTime / moveTime);
		tf.position = Vector3.Lerp(startPosition, desiredPosition, UnityEngine.UIElements.Experimental.Easing.InOutCirc(moveTimer));
	}

	protected override void FindMovementDirection()
	{
	}

	private float GetRadius()
	{
		return projectileRadius;
	}

	protected override bool CheckCollision(Collider collider, Vector3 normal)
	{
		return false;
	}

	protected override void StepMovement()
	{
	}

	protected override void CheckSpawnCollision()
	{
	}

	private void OnDrawGizmosSelected()
	{
	}
}
