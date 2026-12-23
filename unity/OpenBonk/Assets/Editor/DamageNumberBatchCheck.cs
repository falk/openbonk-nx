using System;
using System.Reflection;
using TMPro;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

public static class DamageNumberBatchCheck
{
    const BindingFlags F = BindingFlags.Instance | BindingFlags.NonPublic | BindingFlags.Public;
    static object Get(object o, string f) => o.GetType().GetField(f, F).GetValue(o);
    public static void Run()
    {
        EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
        var prefab = AssetDatabase.LoadAssetAtPath<GameObject>("Assets/GameObject/DamageNumbersNew.prefab");
        var canvas = new GameObject("canvas", typeof(RectTransform), typeof(Canvas)); canvas.GetComponent<Canvas>().renderMode = RenderMode.WorldSpace;
        var cam = new GameObject("cam"); cam.SetActive(false); cam.transform.position = new Vector3(3, 7, -12); PlayerCamera.Instance = cam.AddComponent<PlayerCamera>();
        var batch = DamageNumberBatch.Create(prefab, canvas.transform, 28);
        var refGo = UnityEngine.Object.Instantiate(prefab, canvas.transform); var tmp = refGo.GetComponent<DamageNumbers>().damageText;
        var rnd = new System.Random(5); double worstPos = 0, worstUv = 0, worstW = 0, worstN = 0; int worstC = 0, texts = 0, bad = 0;
        foreach (string text in new[] { "0", "1", "7", "25", "999", "1,234", "9,999", "10K", "12.5K", "3.4Qi", "777.7Sx", "9.1Dc", "-38", "CRIT!", "MEGACRIT!", "Block", "+15 HP", "Evaded" })
        foreach (int size in new[] { 16, 20, 22, 24 })
        {
            var color = new Color((float)rnd.NextDouble(), (float)rnd.NextDouble(), (float)rnd.NextDouble(), 1f);
            var pos = new Vector3((float)rnd.NextDouble() * 60 - 30, (float)rnd.NextDouble() * 20, (float)rnd.NextDouble() * 60 - 30);
            int slot = ((int[])Get(batch, "free"))[(int)Get(batch, "freeCount") - 1];
            if (!batch.Show(text, color, pos, size)) { Debug.LogError("not shown: " + text); bad++; continue; }
            var arr = (Array)Get(batch, "numbers");
            object n = arr.GetValue(slot); n.GetType().GetField("scale", F).SetValue(n, .03f); n.GetType().GetField("end", F).SetValue(n, Time.time + 100f); arr.SetValue(n, slot);
            typeof(DamageNumberBatch).GetMethod("LateUpdate", F).Invoke(batch, null);
            n = arr.GetValue(slot);
            var mesh = batch.GetComponent<MeshFilter>().sharedMesh;
            int used = (int)mesh.GetIndexCount(0) / 6 * 4;
            var v = mesh.vertices; var nn = mesh.normals; var c = mesh.colors32; var uv = new System.Collections.Generic.List<Vector4>(); mesh.GetUVs(0, uv);
            refGo.transform.position = (Vector3)Get(n, "position"); refGo.transform.localScale = Vector3.one * (float)Get(n, "scale");
            refGo.transform.rotation = Quaternion.LookRotation(refGo.transform.position - cam.transform.position);
            tmp.fontSize = size; tmp.color = color; tmp.text = text; tmp.ForceMeshUpdate(true, true);
            var mi = tmp.textInfo.meshInfo[0]; int vis = 0; foreach (char ch in text) if (ch != ' ') vis++;
            if (vis * 4 != used) { Debug.LogError($"{text}: {used} vertices, wanted {vis * 4}"); bad++; }
            Color32 lin = ((Color)(Color32)color).linear;
            for (int i = 0; i < Math.Min(used, vis * 4); i++)
            {
                worstPos = Math.Max(worstPos, (refGo.transform.TransformPoint(mi.vertices[i]) - v[i]).magnitude);
                worstN = Math.Max(worstN, (refGo.transform.TransformDirection(mi.normals != null ? mi.normals[i] : Vector3.back) - nn[i]).magnitude);
                worstUv = Math.Max(worstUv, ((Vector2)mi.uvs0[i] - (Vector2)uv[i]).magnitude);
                worstW = Math.Max(worstW, Math.Abs(mi.uvs0[i].w / uv[i].w - 1));
                worstC = Math.Max(worstC, Math.Max(Math.Abs(lin.r - c[i].r), Math.Max(Math.Abs(lin.g - c[i].g), Math.Abs(lin.b - c[i].b))));
            }
            texts++;
            n = arr.GetValue(slot); n.GetType().GetField("end", F).SetValue(n, -1f); arr.SetValue(n, slot);
            typeof(DamageNumberBatch).GetMethod("LateUpdate", F).Invoke(batch, null);
            if ((int)Get(batch, "live") != 0 || (int)Get(batch, "drawn") != 0 || (int)Get(batch, "freeCount") != 28) { Debug.LogError("slot not returned"); bad++; }
        }
        for (int i = 0; i < 40; i++) batch.Suppress();
        if (!batch.Full || (int)Get(batch, "live") != 28) { Debug.LogError("suppress does not fill the pool"); bad++; }
        bool ok = bad == 0 && worstPos < 1e-3 && worstUv < 1e-5 && worstW < 1e-3 && worstC <= 1 && worstN < 1e-3;
        Debug.Log($"DamageNumberBatchCheck {(ok ? "passed" : "FAILED")} texts={texts} bad={bad} pos={worstPos:g3} uv={worstUv:g3} w={worstW:g3} normal={worstN:g3} color={worstC}");
        EditorApplication.Exit(ok ? 0 : 1);
    }
}
