#if OPENBONK_SWITCH
using UnityEngine;
using UnityEngine.SceneManagement;

// Bake Switch-appropriate runtime defaults directly into the Unity player:
// disable automatic transform-to-physics sync and legacy mouse event raycasts
// on gameplay cameras, and turn on GPU instancing for repeated materials.
// SwitchBuild.SetInstancingStripping keeps the shader variants this needs.
internal static class SwitchRuntimeDefaults
{
    [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.BeforeSceneLoad)]
    private static void Init()
    {
        Physics.autoSyncTransforms = false;
        QualitySettings.maxQueuedFrames = 1;
        SceneManager.sceneLoaded -= OnSceneLoaded;
        SceneManager.sceneLoaded += OnSceneLoaded;
        MapGenerationController.A_GenerationComplete -= EnableInstancing;
        MapGenerationController.A_GenerationComplete += EnableInstancing;
    }

    private static void OnSceneLoaded(Scene scene, LoadSceneMode mode)
    {
        Camera cam = Camera.main;
        if (cam != null)
            cam.eventMask = 0;
        EnableInstancing();
    }

    private static readonly string[] InstancedShaders =
    {
        "MK/Toon/", "Toon/Lit Tri Planar", "Custom/MinimapIcon", "Custom/WorldIcon",
        "Custom/DissolveInstanced_Cutout", "Custom/HitFlash_BuiltIn"
    };

    private static void EnableInstancing()
    {
        foreach (Material mat in Resources.FindObjectsOfTypeAll<Material>()) EnableInstancing(mat);
    }

    internal static void EnableInstancing(GameObject prefab)
    {
        if (prefab == null) return;
        foreach (MeshRenderer renderer in prefab.GetComponentsInChildren<MeshRenderer>(true))
            foreach (Material mat in renderer.sharedMaterials) EnableInstancing(mat);
    }

    private static void EnableInstancing(Material mat)
    {
        if (mat == null || mat.enableInstancing || mat.shader == null) return;
        string name = mat.shader.name;
        foreach (string prefix in InstancedShaders)
            if (name.StartsWith(prefix, System.StringComparison.Ordinal))
            {
                mat.enableInstancing = true;
                return;
            }
    }
}
#endif
