using UnityEngine;
using UnityEngine.Rendering.PostProcessing;

// Keep the render resolution choice separate from the desktop mode index.
// The launcher preference is read before the first Unity scene so that menus
// and gameplay use the same setting. The default leaves the game's own
// resolution selection in control; an explicit launcher choice takes priority.
internal static class AndroidPerformanceSettings
{
    internal static bool LowPerformanceMode
    {
        get
        {
#if UNITY_ANDROID && !UNITY_EDITOR
            return SaveManager.Instance != null && SaveManager.Instance.config?.cfVideoSettings?.low_performance_mode == 1;
#else
            return false;
#endif
        }
    }

    // Positive values are legacy percentages; negative values encode the
    // requested short side in pixels without invalidating existing settings.
    internal static bool UsesLauncherResolution(int value) => value == 50 || value == 75 || value == 100 || (value <= -240 && value >= -2160);

    // aspect is 0 for the device ratio, or a width ratio over height 9
    // (16 = 16:9 like the PC version, 12 = 4:3). The display stretches the
    // smaller backbuffer to fill the screen.
    internal static Vector2Int ScaledSize(int width, int height, int percent, int aspect = 0)
    {
        if (width <= 0 || height <= 0 || !UsesLauncherResolution(percent)) return Vector2Int.zero;
        int longSide = Mathf.Max(width, height), shortSide = Mathf.Min(width, height);
        int scaledWidth = percent < 0 ? (int)((long)longSide * -percent / shortSide) : (int)((long)longSide * percent / 100);
        int scaledHeight = percent < 0 ? -percent : shortSide * percent / 100;
        if (aspect > 0)
        {
            scaledHeight = percent < 0 ? -percent : shortSide * percent / 100;
            scaledWidth = (int)((long)scaledHeight * aspect / 9);
        }
        scaledWidth = Mathf.Max(2, scaledWidth & ~1);
        scaledHeight = Mathf.Max(2, scaledHeight & ~1);
        return new Vector2Int(scaledWidth, scaledHeight);
    }

    internal static Vector2Int PerformanceSize(Vector2Int size, bool lowPerformance)
    {
        int shortSide = Mathf.Min(size.x, size.y);
        return lowPerformance && shortSide > 480 ? ScaledSize(size.x, size.y, -480) : size;
    }

    // The title scene renders separately from the gameplay camera. Keep its
    // backdrop and UI, but avoid extra full-screen passes and HDR targets.
    internal static void ConfigureMenuCamera(Camera camera)
    {
        if (camera == null) return;
        var layer = camera.GetComponent<PostProcessLayer>();
        if (layer != null) layer.enabled = false;
        camera.allowHDR = false;
        camera.allowMSAA = false;
    }

#if UNITY_ANDROID && !UNITY_EDITOR
    private static Vector2Int launcherSize;
    private static Vector2Int defaultSize;
    private static bool appliedPerformanceResolution;
    internal static Vector2Int DefaultSize => defaultSize;
    internal static Vector2Int RequestedSize { get; private set; }

    internal static bool ApplyResolution(Vector2Int gameSize, bool lowPerformance)
    {
        Vector2Int normalSize = launcherSize != Vector2Int.zero ? launcherSize : gameSize;
        if (normalSize == Vector2Int.zero)
        {
            if (!lowPerformance && !appliedPerformanceResolution) return false;
            normalSize = defaultSize;
        }
        Vector2Int target = PerformanceSize(normalSize, lowPerformance);
        bool modeChanged = appliedPerformanceResolution != lowPerformance;
        appliedPerformanceResolution = lowPerformance;
        if (target.x <= 0 || target.y <= 0) return false;
        RequestedSize = target;
        if (modeChanged || target.x != Screen.width || target.y != Screen.height)
            Screen.SetResolution(target.x, target.y, launcherSize != Vector2Int.zero ? FullScreenMode.FullScreenWindow : Screen.fullScreenMode);
        return true;
    }

    [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.BeforeSceneLoad)]
    private static void Apply()
    {
#if OPENBONK_SWITCH
        return;
#else
        Resolution physical = Screen.currentResolution;
        int width = physical.width > 0 ? physical.width : Screen.width;
        int height = physical.height > 0 ? physical.height : Screen.height;
        defaultSize = ScaledSize(Screen.width > 0 ? Screen.width : width, Screen.height > 0 ? Screen.height : height, 100);
        try
        {
            using var unity = new AndroidJavaClass("com.unity3d.player.UnityPlayer");
            using var activity = unity.GetStatic<AndroidJavaObject>("currentActivity");
            using var prefs = activity.Call<AndroidJavaObject>("getSharedPreferences", "openbonk_launcher", 0);
            int percent = prefs.Call<int>("getInt", "render_resolution_percent", 0);
            int aspect = prefs.Call<int>("getInt", "render_aspect", 0);
            launcherSize = ScaledSize(width, height, percent, aspect);
            if (launcherSize == Vector2Int.zero) return;
            ApplyResolution(Vector2Int.zero, false);
            Debug.Log("OpenBonk render resolution requested: " + launcherSize.x + "x" + launcherSize.y + " (setting " + percent + ", aspect " + aspect + ")");
            var reporter = new GameObject("Android resolution report"); Object.DontDestroyOnLoad(reporter);
            reporter.AddComponent<AndroidResolutionReport>();
        }
        catch (System.Exception e) { Debug.LogWarning("Could not apply render resolution: " + e.Message); }
#endif
    }
#endif
}

#if UNITY_ANDROID && !UNITY_EDITOR
internal sealed class AndroidResolutionReport : MonoBehaviour
{
    private System.Collections.IEnumerator Start()
    {
        yield return new WaitForSecondsRealtime(3f);
        Debug.Log("OpenBonk render resolution active: " + Screen.width + "x" + Screen.height);
        Destroy(gameObject);
    }
}
#endif
