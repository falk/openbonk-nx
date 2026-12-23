#if OPENBONK_SWITCH
using UnityEngine;
using UnityEngine.SceneManagement;

// Bake Switch-appropriate runtime defaults directly into the Unity player:
// disable automatic transform-to-physics sync, disable legacy mouse event
// raycasts on gameplay cameras, and apply Lite video defaults on fresh saves.
internal static class SwitchRuntimeDefaults
{
    [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.BeforeSceneLoad)]
    private static void Init()
    {
        Physics.autoSyncTransforms = false;
        QualitySettings.maxQueuedFrames = 1;
        SceneManager.sceneLoaded -= OnSceneLoaded;
        SceneManager.sceneLoaded += OnSceneLoaded;
        MapGenerationController.A_GenerationComplete -= EnableMkToonInstancing;
        MapGenerationController.A_GenerationComplete += EnableMkToonInstancing;
    }

    private static void OnSceneLoaded(Scene scene, LoadSceneMode mode)
    {
        Camera cam = Camera.main;
        if (cam != null)
            cam.eventMask = 0;
        EnableMkToonInstancing();
    }

    private static void EnableMkToonInstancing()
    {
        Material[] mats = Resources.FindObjectsOfTypeAll<Material>();
        for (int i = 0; i < mats.Length; i++)
        {
            Material mat = mats[i];
            if (mat == null || mat.enableInstancing) continue;
            Shader sh = mat.shader;
            if (sh != null && (sh.name.StartsWith("MK/Toon/") ||
                sh.name.StartsWith("Custom/MinimapIcon") ||
                sh.name.StartsWith("Custom/WorldIcon") ||
                sh.name.StartsWith("Custom/DissolveInstanced_Cutout") ||
                sh.name.StartsWith("Custom/HitFlash_BuiltIn")))
                mat.enableInstancing = true;
        }
    }
}
#endif
