using System;
using System.IO;
using System.Linq;
using UnityEditor;
using UnityEditor.Build;
using UnityEditor.Build.Reporting;
using UnityEngine;
using UnityEngine.Rendering;

public static class SwitchBuild
{
    private const string SwitchDefine = "OPENBONK_SWITCH";

    public static void BuildSwitchApk()
    {
        string outputPath = Environment.GetEnvironmentVariable("OPENBONK_SWITCH_APK");
        if (string.IsNullOrWhiteSpace(outputPath))
            outputPath = Path.GetFullPath("OpenBonk-Switch.apk");

        string dir = Path.GetDirectoryName(outputPath);
        if (!string.IsNullOrEmpty(dir))
            Directory.CreateDirectory(dir);

        var namedTarget = NamedBuildTarget.Android;
        string defines = PlayerSettings.GetScriptingDefineSymbols(namedTarget);
        var defineList = defines.Split(new[] { ';' }, StringSplitOptions.RemoveEmptyEntries).ToList();
        if (!defineList.Contains(SwitchDefine))
        {
            defineList.Add(SwitchDefine);
            PlayerSettings.SetScriptingDefineSymbols(namedTarget, string.Join(";", defineList));
        }

        // Switch-targeted ARM64 IL2CPP Vulkan configuration.
        PlayerSettings.SetScriptingBackend(namedTarget, ScriptingImplementation.IL2CPP);
        PlayerSettings.Android.targetArchitectures = AndroidArchitecture.ARM64;
        PlayerSettings.SetManagedStrippingLevel(namedTarget, ManagedStrippingLevel.Medium);
        PlayerSettings.stripEngineCode = true;
        PlayerSettings.SetUseDefaultGraphicsAPIs(BuildTarget.Android, false);
        PlayerSettings.SetGraphicsAPIs(BuildTarget.Android, new[] { GraphicsDeviceType.Vulkan });
        PlayerSettings.SetIl2CppCompilerConfiguration(namedTarget, Il2CppCompilerConfiguration.Master);
        Physics.autoSyncTransforms = false;

        string[] scenes = EditorBuildSettings.scenes
            .Where(s => s.enabled && !string.IsNullOrEmpty(s.path))
            .Select(s => s.path)
            .ToArray();
        if (scenes.Length == 0)
            throw new InvalidOperationException("No enabled scenes found in EditorBuildSettings.");

        var options = new BuildPlayerOptions
        {
            scenes = scenes,
            locationPathName = outputPath,
            target = BuildTarget.Android,
            options = BuildOptions.None,
        };

        BuildReport report = BuildPipeline.BuildPlayer(options);
        if (report.summary.result != BuildResult.Succeeded)
            throw new Exception($"Switch APK build failed: {report.summary.result} ({report.summary.totalErrors} errors)");

        Debug.Log($"[SwitchBuild] Built {outputPath} ({report.summary.totalSize / (1024.0 * 1024.0):F1} MB)");
    }
}
