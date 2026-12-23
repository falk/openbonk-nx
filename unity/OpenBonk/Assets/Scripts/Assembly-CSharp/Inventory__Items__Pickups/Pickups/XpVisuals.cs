using UnityEngine;

namespace Inventory__Items__Pickups.Pickups
{
	public class XpVisuals : MonoBehaviour
	{
		private enum XpTier
		{
			Low = 0,
			Medium = 10,
			High = 50
		}

		public ParticleSystem ps;

		private ParticleSystem.MainModule psMain;

		public Pickup pickup;

		public Color c_low;

		public Color c_mid;

		public Color c_high;

		public Color c_echo;

		private XpTier currentXpTier;

		// Drawn by XpOrbBatch.
		internal int slot = -1;
		internal Color32 color;
		internal float scale = 1f, born;

		private void OnEnable()
		{
			born = Time.time;
			if (slot < 0 && ps != null && pickup != null) XpOrbBatch.Add(this);
			// A pooled Echo Shard may have the same tier as the next ordinary XP.
			// Force the next pickup value notification to restore its tier color.
			currentXpTier = (XpTier)(-1);
		}

		private void Awake()
		{
			if (pickup != null) pickup.A_ValueUpdated += OnValueUpdated;
			color = c_low.linear;
			if (ps != null)
			{
				psMain = ps.main;
				psMain.playOnAwake = false;
				ps.Stop(true, ParticleSystemStopBehavior.StopEmittingAndClear);
				ps.GetComponent<ParticleSystemRenderer>().enabled = false;
			}
		}

		private void OnDisable()
		{
			XpOrbBatch.Remove(this);
		}

		private void OnDestroy()
		{
			if (pickup != null) pickup.A_ValueUpdated -= OnValueUpdated;
		}


		public void SetEchoXp()
		{
			color = c_echo.linear;
		}

		private void OnValueUpdated(int newValue)
		{
			XpTier tier = GetXpTier(newValue);
			if (tier == currentXpTier) return;
			currentXpTier = tier;
			color = (tier == XpTier.High ? c_high : tier == XpTier.Medium ? c_mid : c_low).linear;
			scale = tier == XpTier.High ? 1.5f : tier == XpTier.Medium ? 1.25f : 1f;
			transform.localScale = Vector3.one * scale;
		}

		private XpTier GetXpTier(int value)
		{
			return value >= 50 ? XpTier.High : value >= 10 ? XpTier.Medium : XpTier.Low;
		}
	}
}
