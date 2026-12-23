using Assets.Scripts.Actors.Enemies;
using System.Collections.Generic;
using Assets.Scripts.Actors;
using Assets.Scripts.Inventory.Stats;
using Assets.Scripts.Inventory__Items__Pickups.Stats;
using Assets.Scripts.Inventory__Items__Pickups.Weapons;
using Assets.Scripts.Managers;
using Assets.Scripts.Menu.Shop;
using Assets.Scripts.Objects.Pooling;
using UnityEngine;

namespace Assets.Scripts.Inventory__Items__Pickups.Items.ItemImplementations
{
	public class ItemGrandmasSecretTonic : ItemBase
	{
		private static readonly EnemyHits qh = new EnemyHits();

		private float critChanceTotal = .02f;

		private float baseRadius = 3f;

		private float radiusPerAmount = 1f;

		private float maxRadius = 8f;

		private float radius;

		private float damageSpreadMultiplier = .5f;

		private float procChance = .5f;

		private DamageContainer procDc;

		private string damageSource;

		private Dictionary<Enemy, float> numTimesEnemiesHit;

		private float totalDamage;

		private readonly List<Enemy> _tmpKeys;

		private int maxProcsPerTick = 100;

		private int numProcsThisTick;

		protected override void OnInitOrAmountChanged()
		{
			radius = Mathf.Clamp((baseRadius + radiusPerAmount * amount) * PlayerStats.GetStat(EStat.SizeMultiplier), 1f, maxRadius);
		}

		public ItemGrandmasSecretTonic(ItemInventory itemInventoryRef)
			: base(itemInventoryRef)
		{
			damageSource = EItem.GrandmasSecretTonic.ToString();
			procDc = new DamageContainer(0f, damageSource);
			numTimesEnemiesHit = new Dictionary<Enemy, float>(RefEq<Enemy>.I);
			_tmpKeys = new List<Enemy>();
		}

		public override void Init()
		{
			SetStat(new StatModifier { stat = EStat.CritChance, modifyType = EStatModifyType.Flat, modification = critChanceTotal });
		}

		public override void Cleanup()
		{
			// The bonus is installed once in Init, independent of stack count.
			// Queue its recalculation before the last copy leaves the inventory.
			SetStat(new StatModifier { stat = EStat.CritChance, modifyType = EStatModifyType.Flat, modification = 0f });
		}

		public override void PreAttack(DamageContainer dc, StatComponents itemAttackModifier)
		{
		}

		public override bool HasPreAttackProc()
		{
			return false;
		}

		public override void ProcOnHitEffects(DamageContainer dc)
		{
			if (numProcsThisTick >= maxProcsPerTick || dc == null || !dc.crit || dc.enemy == null || !ItemUtility.TryProc(procChance, dc.procCoefficient)) return;
			numProcsThisTick++;
			int count = EnemyTargeting.Query(qh, dc.enemy.GetCenterPosition(), radius);
			for (int i = 0; i < count; i++)
			{
				Enemy target = qh.en[i];
				numTimesEnemiesHit.TryGetValue(target, out float accumulated);
				numTimesEnemiesHit[target] = accumulated + dc.damage;
			}
		}

		public override bool HasOnHitEffectProc()
		{
			return true;
		}

		public override void LateFixedUpdate()
		{
			totalDamage = 0f;
			if (numTimesEnemiesHit.Count == 0) return;
			_tmpKeys.Clear();
			_tmpKeys.AddRange(numTimesEnemiesHit.Keys);
			for (int i = 0; i < _tmpKeys.Count; i++)
			{
				Enemy enemy = _tmpKeys[i];
				if (enemy.IsDeadOrDyingNextFrame()) continue;
				procDc.Reuse(0f, damageSource);
				procDc.damage = numTimesEnemiesHit[enemy] * damageSpreadMultiplier;
				procDc.enemy = enemy;
				enemy.DamageFromPlayerOther(procDc);
				totalDamage += procDc.damage;
				GameObject fx = PoolManager.Instance != null && PoolManager.Instance.grandmaTonicPool != null ? PoolManager.Instance.grandmaTonicPool.Get() : null;
				if (fx != null) { Vector3 offset = Random.insideUnitSphere; offset.y = 0f; fx.transform.position = enemy.GetCenterPosition() + offset * .5f; fx.SetActive(true); }
			}
			numTimesEnemiesHit.Clear();
		}

		public override void Tick()
		{
			numProcsThisTick = 0;
		}

		protected override Dictionary<string, object> GetLocalizationKeys()
		{
			return new Dictionary<string, object> { ["value1"] = string.Format("{0}%", procChance * 100f), ["value2"] = string.Format("{0}%", damageSpreadMultiplier * 100f) };
		}
	}
}
