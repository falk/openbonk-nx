using System;
using System.Collections.Generic;
using Assets.Scripts.Actors;
using Assets.Scripts.Inventory__Items__Pickups.Stats;
using Assets.Scripts.Menu.Shop;
using Assets.Scripts.Saves___Serialization.Progression.Challenges;
using Assets.Scripts.Utility;

namespace Assets.Scripts.Inventory__Items__Pickups.Items
{
	public class ItemInventory
	{
		public Dictionary<EItem, ItemBase> items = new Dictionary<EItem, ItemBase>();

		public static Action<EStat> A_StatsChanged;

		public static Action<EItem> A_ItemAdded;

		public static Action<EItem, bool> A_ItemRemoved;

		private HashSet<EItem> itemsWithOnHitProcs = new HashSet<EItem>();

		private HashSet<EItem> itemsWithPreAttackProcs = new HashSet<EItem>();

		private List<EItem> itemsWithOnHitSorted = new List<EItem>();

		private List<EItem> itemsSorted = new List<EItem>();

		private Dictionary<EItem, string> itemToStringCache = new Dictionary<EItem, string>();

		// The same items in the same order as the collections above, resolved once per change
		// instead of with a dictionary lookup per item per hit.
		private ItemBase[] tickItems = new ItemBase[0];

		private ItemBase[] onHitItems = new ItemBase[0];

		private ItemBase[] preAttackItems = new ItemBase[0];

		private ItemBase[] allItems = new ItemBase[0];

		private int lamps;

		private DamageContainer postDamageDc = new DamageContainer(0f, "");

		public ItemInventory()
		{
			LateFixedUpdate.A_LateUpdate += OnLateFixedUpdate;
		}

		public void AddItem(EItem eItem)
		{
			if (ChallengesTracker.HasChallengeModifier(ChallengesTracker.MODIFIER_NO_ITEMS) && eItem != EItem.CryptKey && eItem != EItem.CageKey) return;
			if (!items.TryGetValue(eItem, out ItemBase item))
			{
				item = ItemFactory.CreateItem(eItem, this);
				item.Init();
				items.Add(eItem, item);
			}
			item.AddAmount();
			if (!itemsSorted.Contains(eItem)) { itemsSorted.Add(eItem); SortItems(); }
			if (item.HasOnHitEffectProc() && itemsWithOnHitProcs.Add(eItem)) { itemsWithOnHitSorted.Add(eItem); SortOnHitItems(); }
			if (item.HasPreAttackProc()) itemsWithPreAttackProcs.Add(eItem);
			Rebuild();
			A_ItemAdded?.Invoke(eItem);
		}

		public void AddItem(EItem eItem, int count)
		{
			for (int i = 0; i < count; i++) AddItem(eItem);
		}

		public ItemBase GetItem(EItem eItem)
		{
			return items.TryGetValue(eItem, out ItemBase item) ? item : null;
		}

		public void RemoveItem(EItem eItem, bool showEffect = true)
		{
			if (!items.TryGetValue(eItem, out ItemBase item)) return;
			item.RemoveAmount();
			if (item.amount <= 0)
			{
				if (item.HasOnHitEffectProc() && itemsWithOnHitProcs.Remove(eItem) && itemsWithOnHitSorted.Remove(eItem)) SortOnHitItems();
				if (item.HasPreAttackProc()) itemsWithPreAttackProcs.Remove(eItem);
				item.Cleanup();
				items.Remove(eItem);
				if (itemsSorted.Remove(eItem)) SortItems();
			}
			Rebuild();
			A_ItemRemoved?.Invoke(eItem, showEffect);
		}

		private void Rebuild()
		{
			int n = 0;
			var tick = new ItemBase[itemsSorted.Count];
			foreach (EItem item in itemsSorted) tick[n++] = items[item];
			n = 0;
			var onHit = new ItemBase[itemsWithOnHitSorted.Count];
			foreach (EItem item in itemsWithOnHitSorted) onHit[n++] = items[item];
			n = 0;
			var pre = new ItemBase[itemsWithPreAttackProcs.Count];
			foreach (EItem item in itemsWithPreAttackProcs) pre[n++] = items[item];
			n = 0;
			var all = new ItemBase[items.Count];
			foreach (ItemBase item in items.Values) all[n++] = item;
			tickItems = tick;
			onHitItems = onHit;
			preAttackItems = pre;
			allItems = all;
			lamps = GetAmount(EItem.OverpoweredLamp);
		}

		private void SortItems()
		{
			itemsSorted.Sort((a, b) => DataManager.Instance.GetItem(a).itemTickPriority.CompareTo(DataManager.Instance.GetItem(b).itemTickPriority));
		}

		private void SortOnHitItems()
		{
			itemsWithOnHitSorted.Sort((a, b) => DataManager.Instance.GetItem(a).itemTickPriority.CompareTo(DataManager.Instance.GetItem(b).itemTickPriority));
		}

		public void Tick()
		{
			if (MyTime.paused) return;
			ItemBase[] list = tickItems;
			for (int i = 0; i < list.Length; i++) list[i].Tick();
		}

		public StatComponents PreAttack(DamageContainer dc, StatComponents itemModifierStatComponents)
		{
			itemModifierStatComponents.Recycle();
			ItemBase[] list = preAttackItems;
			for (int i = 0; i < list.Length; i++) list[i].PreAttack(dc, itemModifierStatComponents);
			return itemModifierStatComponents;
		}

		public void PostDamage(DamageContainer dc)
		{
			if (dc.procCoefficient <= 0f) return;
			postDamageDc.Copy(dc);
			ItemBase[] list = onHitItems;
			int repetitions = 1 + lamps;
			for (int i = 0; i < repetitions; i++)
			{
				for (int j = 0; j < list.Length; j++)
				{
					if ((object)dc.enemy == null) break;
					list[j].ProcOnHitEffects(postDamageDc);
				}
			}
		}

		public void BeforePlayerDamage(DamageContainer dc)
		{
			foreach (EItem item in itemsSorted)
				if (items[item] is OpenBonkStackingItem external) external.BeforePlayerDamage(dc);
		}

		private void OnLateFixedUpdate()
		{
			if (MyTime.paused) return;
			ItemBase[] list = allItems;
			for (int i = 0; i < list.Length; i++) list[i].LateFixedUpdate();
		}

		public void StatWasModified(EStat stat)
		{
			A_StatsChanged?.Invoke(stat);
		}

		public int GetAmount(EItem eItem)
		{
			return items.TryGetValue(eItem, out ItemBase item) ? item.amount : 0;
		}

		public int GetUniqueItemsInRarity(EItemRarity itemRarity)
		{
			int count = 0;
			foreach (EItem item in items.Keys)
				if (DataManager.Instance.GetItem(item).rarity == itemRarity) count++;
			return count;
		}

		public void Cleanup()
		{
			LateFixedUpdate.A_LateUpdate -= OnLateFixedUpdate;
			foreach (ItemBase item in items.Values) item.Cleanup();
			itemsWithOnHitProcs.Clear();
		}
	}
}
