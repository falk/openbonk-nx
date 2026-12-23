using Assets.Scripts.Menu.Shop;
using Assets.Scripts.Actors.Player;
using TMPro;
using UnityEngine;
using UnityEngine.UI;

public class StatEntry : MonoBehaviour
{
	public RawImage icon;

	public TextMeshProUGUI t_stat;

	public TextMeshProUGUI t_value;

	private EStat stat;
#if OPENBONK_SWITCH
	private UnityEngine.Localization.Locale nameLocale;
	private string lastValueText;
#endif

	public ToolTipObject toolTipObject;

	private void OnEnable()
	{
	}

	private void RefreshValues()
	{
	}

	public void Set(EStat stat)
	{
#if OPENBONK_SWITCH
		var locale = UnityEngine.Localization.Settings.LocalizationSettings.SelectedLocale;
		if (locale == null || this.stat != stat || nameLocale != locale)
		{
			this.stat = stat;
			nameLocale = locale;
			t_stat.text = EnumUtility.EnumToReadable(stat);
		}
		bool preciseExternalPassive = MyPlayer.Instance != null && MyPlayer.Instance.inventory != null && MyPlayer.Instance.inventory.passiveAbility is OpenBonkLevelPassive;
		string formatted = StatsUi.FormatStat(stat, Assets.Scripts.Inventory.Stats.PlayerStats.GetStat(stat), preciseExternalPassive);
		if (!string.Equals(lastValueText, formatted, System.StringComparison.Ordinal))
		{
			lastValueText = formatted;
			t_value.text = formatted;
		}
#else
		this.stat = stat;
		t_stat.text = EnumUtility.EnumToReadable(stat);
		bool preciseExternalPassive = MyPlayer.Instance != null && MyPlayer.Instance.inventory != null && MyPlayer.Instance.inventory.passiveAbility is OpenBonkLevelPassive;
		t_value.text = StatsUi.FormatStat(stat, Assets.Scripts.Inventory.Stats.PlayerStats.GetStat(stat), preciseExternalPassive);
#endif
	}
}
