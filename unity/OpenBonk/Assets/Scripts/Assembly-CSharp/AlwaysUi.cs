using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.Video;

public class AlwaysUi : MonoBehaviour
{
	public UiTextPopup UiTextPopup;

	public SelectionArrow selectionArrow;

	public GameObject resolutionWindow;

	public GameObject languageWindow;

	public DynamicWindows dynamicWindows;

	public ConfigWarning configWarning;

	public TooltipNew tooltipNew;

	public static AlwaysUi Instance;

	private VideoPlayer[] buffering;

	private void Awake()
	{
		if (Instance != null) { Destroy(gameObject); return; }
		Instance = this;
		buffering = GetComponentsInChildren<VideoPlayer>(true);
		SceneManager.sceneLoaded += OnSceneLoaded;
	}

	private void OnDestroy()
	{
		SceneManager.sceneLoaded -= OnSceneLoaded;
	}

	// Only the main menu shows the "loading" clip; it used to keep playing during runs.
	private void OnSceneLoaded(Scene scene, LoadSceneMode mode)
	{
		foreach (var player in buffering) if (player != null) player.enabled = scene.name == "MainMenu";
	}

	public void OpenLanguageWindow()
	{
		if (languageWindow != null) languageWindow.SetActive(true);
	}


	private void OnApplicationFocus(bool hasFocus)
	{
	}

	private void OnApplicationPause()
	{
	}
}
