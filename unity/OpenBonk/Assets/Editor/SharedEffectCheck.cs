using System;
using System.Collections.Generic;
using System.Linq;
using System.Reflection;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

// Compares the shared effects and the one-mesh XP orbs with the pooled prefabs.
public static class SharedEffectCheck
{
    const BindingFlags F = BindingFlags.Instance | BindingFlags.Static | BindingFlags.NonPublic | BindingFlags.Public;
    static int bad;
    static void Fail(string s) { bad++; Debug.LogError("SharedEffectCheck: " + s); }
    static object Get(object o, string f) => o.GetType().GetField(f, F).GetValue(o);
    static void Call(object o, string m, params object[] a) => o.GetType().GetMethod(m, F).Invoke(o, a);
    static readonly ParticleSystem.Particle[] buf = new ParticleSystem.Particle[8192];

    struct Stat { public double n, size, dist, y, speed, alpha, r, g, b, life; public int samples; }

    static void Sample(ParticleSystem ps, Vector3 centre, ref Stat s)
    {
        int n = ps.GetParticles(buf); s.n += n; s.samples++;
        bool world = ps.main.simulationSpace == ParticleSystemSimulationSpace.World;
        float k = ps.transform.lossyScale.x;
        if (ps.main.scalingMode == ParticleSystemScalingMode.Local) k = ps.transform.localScale.x;
        for (int i = 0; i < n; i++)
        {
            Vector3 p = world ? buf[i].position : ps.transform.position + ps.transform.rotation * (buf[i].position * k);
            Vector3 v = world ? buf[i].totalVelocity : buf[i].totalVelocity * k;
            s.size += buf[i].GetCurrentSize(ps) * k; s.dist += (p - centre).magnitude; s.y += p.y - centre.y; s.speed += v.magnitude;
            Color32 c = buf[i].GetCurrentColor(ps); s.alpha += c.a; s.r += c.r; s.g += c.g; s.b += c.b; s.life += buf[i].remainingLifetime;
        }
    }

    static void Effect(string file, float timeout, bool rotates, float step)
    {
        var prefab = AssetDatabase.LoadAssetAtPath<GameObject>("Assets/GameObject/" + file + ".prefab");
        var shared = SharedEffect.Create(prefab, timeout, 512, rotates);
        if (shared == null) { Fail(file + " is not supported"); return; }
        var sharedSystems = shared.GetComponentsInChildren<ParticleSystem>(true).Where(p => p.transform.parent.name != "sound").ToArray();
        var names = prefab.GetComponentsInChildren<ParticleSystem>(true).Select(p => p.name).ToArray();
        var rotation = rotates ? Quaternion.Euler(20, 130, 0) : Quaternion.identity;
        const int copies = 200;
        int ticks = Mathf.CeilToInt(timeout / step - .001f);
        var a = new Dictionary<string, Stat[]>(); var b = new Dictionary<string, Stat[]>();
        foreach (var n in names) { a[n] = new Stat[ticks]; b[n] = new Stat[ticks]; }
        // Pooled copies, one at a time.
        var centre = new Vector3(13, 5, -21);
        for (int c = 0; c < copies; c++)
        {
            var go = UnityEngine.Object.Instantiate(prefab); go.transform.SetPositionAndRotation(centre, rotation);
            var root = go.GetComponent<ParticleSystem>(); var systems = go.GetComponentsInChildren<ParticleSystem>(true);
            go.name = prefab.name;
            foreach (var ps in systems) { ps.Stop(false, ParticleSystemStopBehavior.StopEmittingAndClear); ps.useAutoRandomSeed = false; ps.randomSeed = (uint)(c * 97 + ps.name.GetHashCode()); }
            root.Play(true);
            for (int t = 0; t < ticks; t++) { root.Simulate(step, true, false, false); foreach (var ps in systems) Sample(ps, centre, ref a[ps.name][t]); }
            UnityEngine.Object.DestroyImmediate(go);
        }
        // The same number of uses of the shared copy, all at one place and time.
        var parts = (Array)Get(shared, "parts");
        foreach (var ps in sharedSystems) if (!IsPassive(ps, sharedSystems)) ps.Play(true);
        var emit = typeof(SharedEffect).GetMethod("Emit", F);
        double clock = 0; float now = Time.time;
        for (int c = 0; c < copies; c++) if (!shared.Spawn(centre, rotation)) Fail(file + " refused a spawn");
        var pending = typeof(SharedEffect).GetField("pending", F); var pendingCount = typeof(SharedEffect).GetField("pendingCount", F);
        for (int t = 0; t < ticks; t++)
        {
            clock += step;
            // The editor clock stands still, so move the queue back instead.
            var q = (Array)pending.GetValue(shared); int count = (int)pendingCount.GetValue(shared);
            for (int i = 0; i < count; i++) { object e = q.GetValue(i); foreach (var f in new[] { "next", "end" }) { var fi = e.GetType().GetField(f, F); fi.SetValue(e, (float)fi.GetValue(e) - step); } q.SetValue(e, i); }
            foreach (var ps in sharedSystems) if (!IsPassive(ps, sharedSystems)) ps.Simulate(step, true, false, false);
            Call(shared, "LateUpdate");
            foreach (var ps in sharedSystems) Sample(ps, centre, ref b[ps.name.Replace("(Clone)", "")][t]);
        }
        foreach (var n in names)
        {
            var line = new System.Text.StringBuilder($"FX {file}/{n}");
            foreach (int t in new[] { 0, ticks / 8, ticks / 4, ticks / 2, ticks * 3 / 4, ticks - 1 }.Distinct())
            {
                Stat x = a[n][t], y = b[n][t]; double p = Math.Max(1, x.n), r = Math.Max(1, y.n);
                line.Append($"\n   t={(t + 1) * step:0.000} count {x.n / copies:0.00}/{y.n / copies:0.00} size {x.size / p:0.000}/{y.size / r:0.000} dist {x.dist / p:0.000}/{y.dist / r:0.000} y {x.y / p:0.000}/{y.y / r:0.000} speed {x.speed / p:0.00}/{y.speed / r:0.00} alpha {x.alpha / p:0}/{y.alpha / r:0} rgb {x.r / p:0},{x.g / p:0},{x.b / p:0}/{y.r / r:0},{y.g / r:0},{y.b / r:0} left {x.life / p:0.000}/{y.life / r:0.000}");
            }
            Debug.Log(line.ToString());
        }
        UnityEngine.Object.DestroyImmediate(shared.gameObject);
    }

    static bool IsPassive(ParticleSystem ps, ParticleSystem[] all) => all.Any(o => { var s = o.subEmitters; if (!s.enabled) return false; for (int i = 0; i < s.subEmittersCount; i++) if (s.GetSubEmitterSystem(i) == ps) return true; return false; });

    static void Describe(string file)
    {
        var prefab = AssetDatabase.LoadAssetAtPath<GameObject>("Assets/GameObject/" + file + ".prefab");
        var sb = new System.Text.StringBuilder("WHY " + file + ": " + string.Join(",", prefab.GetComponentsInChildren<Component>(true).Where(c => !(c is Transform)).Select(c => c == null ? "missing" : c.GetType().Name).Distinct()));
        foreach (var ps in prefab.GetComponentsInChildren<ParticleSystem>(true))
        {
            var m = ps.main; var e = ps.emission; var so = ps.sizeOverLifetime;
            sb.Append($"\n   {ps.name}<{ps.transform.parent?.name}> pos {ps.transform.localPosition} rot {ps.transform.localEulerAngles} scale {ps.transform.localScale} {m.simulationSpace} {m.scalingMode} loop {m.loop} prewarm {m.prewarm} awake {m.playOnAwake} stop {m.stopAction} trails {ps.trails.enabled} lights {ps.lights.enabled} inh {ps.inheritVelocity.enabled} trig {ps.trigger.enabled} ext {ps.externalForces.enabled} custom {ps.customData.enabled} emission {e.enabled} rot {e.rateOverTime.mode} {e.rateOverTime.constantMax} rod {e.rateOverDistance.constantMax} bursts {e.burstCount} delay {m.startDelay.mode} {m.startDelay.constantMax} life {m.startLifetime.mode} {m.startLifetime.constantMin}-{m.startLifetime.constantMax} dur {m.duration} shape {ps.shape.enabled} speed {m.startSpeed.mode} {m.startSpeed.constantMax} render {ps.GetComponent<ParticleSystemRenderer>().renderMode} {ps.GetComponent<ParticleSystemRenderer>().alignment} active {ps.gameObject.activeSelf}");
            for (int i = 0; i < e.burstCount; i++) { var b = e.GetBurst(i); sb.Append($" burst[{b.time} x{b.cycleCount} p{b.probability} {b.count.mode} {b.count.constantMin}-{b.count.constantMax}]"); }
            if (so.enabled) sb.Append($" size {so.size.mode} x{so.size.curveMultiplier} sep {so.separateAxes} keys {(so.size.curve == null ? "" : string.Join(" ", so.size.curve.keys.Select(k => $"({k.time:0.###},{k.value:0.###},{k.inTangent:0.##},{k.outTangent:0.##},{k.weightedMode})")))}");
        }
        Debug.Log(sb.ToString());
    }

    static void Orbs()
    {
        var prefab = AssetDatabase.LoadAssetAtPath<GameObject>("Assets/GameObject/XpPickup.prefab");
        var camGo = new GameObject("cam"); camGo.SetActive(false); var cam = camGo.AddComponent<Camera>(); camGo.transform.SetPositionAndRotation(new Vector3(3, 7, -12), Quaternion.Euler(25, 15, 0));
        var player = camGo.AddComponent<PlayerCamera>(); player.camera = cam; PlayerCamera.Instance = player;
        double pos = 0, uv = 0, normal = 0; int color = 0, checkedOrbs = 0;
        foreach (int value in new[] { 1, 12, 60, -1 })
            for (int frame = 0; frame < 7; frame++)
            {
                var place = new Vector3(4 + frame, 1, 3);
                var old = UnityEngine.Object.Instantiate(prefab); old.transform.position = place;
                var ps = old.GetComponentInChildren<ParticleSystem>();
                string tier = value < 0 ? "c_echo" : value >= 50 ? "c_high" : value >= 10 ? "c_mid" : "c_low";
                float scale = value >= 50 ? 1.5f : value >= 10 ? 1.25f : 1f;
                old.transform.localScale = Vector3.one * scale;
                var visuals = old.GetComponentsInChildren<MonoBehaviour>().First(m => m.GetType().Name == "XpVisuals");
                var col = (Color)Get(visuals, tier);
                var main = ps.main; main.startColor = col;
                float age = (frame + .5f) / 7f * .5f;
                ps.Stop(true, ParticleSystemStopBehavior.StopEmittingAndClear); ps.Simulate(age, true, true, false);
                var want = new Mesh(); ps.GetComponent<ParticleSystemRenderer>().BakeMesh(want, cam, ParticleSystemBakeMeshOptions.BakePosition | ParticleSystemBakeMeshOptions.BakeRotationAndScale);

                var go = UnityEngine.Object.Instantiate(prefab); go.transform.position = place; go.transform.localScale = Vector3.one * scale;
                var mine = go.GetComponentsInChildren<MonoBehaviour>().First(m => m.GetType().Name == "XpVisuals");
                Call(mine, "Awake"); Call(mine, "OnEnable");
                var set = mine.GetType(); set.GetField("scale", F).SetValue(mine, scale); set.GetField("color", F).SetValue(mine, (Color32)col.linear); set.GetField("born", F).SetValue(mine, Time.time - age);
                var pickup = go.GetComponent<Pickup>(); typeof(Pickup).GetField("at", F).SetValue(pickup, place);
                var batch = (XpOrbBatch)typeof(XpOrbBatch).GetField("instance", F).GetValue(null);
                Call(batch, "LateUpdate");
                var got = batch.GetComponent<MeshFilter>().sharedMesh;
                if (want.vertexCount != 4 || got.GetIndexCount(0) != 6) { Fail($"orb value {value} frame {frame}: {want.vertexCount} vertices, {got.GetIndexCount(0)} indices"); }
                else
                {
                    var wv = want.vertices; var wu = want.uv; var wc = want.colors32; var wn = want.normals; var gv = got.vertices; var gu = got.uv; var gc = got.colors32; var gn = got.normals;
                    for (int i = 0; i < 4; i++)
                    {
                        int j = Enumerable.Range(0, 4).OrderBy(k => (wv[k] - gv[i]).sqrMagnitude).First();
                        pos = Math.Max(pos, (wv[j] - gv[i]).magnitude); uv = Math.Max(uv, (wu[j] - gu[i]).magnitude); if (wn.Length == 4) normal = Math.Max(normal, (wn[j] - gn[i]).magnitude);
                        Color32 srgb = wc[j]; // baked colours are linear already
                        color = Math.Max(color, Math.Max(Math.Abs(srgb.r - gc[i].r), Math.Max(Math.Abs(srgb.g - gc[i].g), Math.Max(Math.Abs(srgb.b - gc[i].b), Math.Abs(srgb.a - gc[i].a)))));
                    }
                    checkedOrbs++;
                }
                Call(mine, "OnDisable");
                if ((int)Get(batch, "count") != 0) Fail("orb not removed");
                UnityEngine.Object.DestroyImmediate(old); UnityEngine.Object.DestroyImmediate(go);
            }
        Debug.Log($"ORBS checked={checkedOrbs} pos={pos:g3} uv={uv:g3} normal={normal:g3} color={color}");
        if (pos > 1e-3 || uv > 1e-4 || color > 1 || checkedOrbs != 28) Fail("orbs differ");
    }

    public static void Run()
    {
        EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
        try
        {
            Orbs();
            Effect("LightningStrikeFx", .4f, false, 1f / 60);
            Effect("GeneralProjectileHit", AssetDatabase.LoadAssetAtPath<GameObject>("Assets/GameObject/GeneralProjectileHit.prefab").GetComponent<AttackHit>().timeout, true, 1f / 60);
            Effect("CritEffect", .5f, false, 1f / 60);
            Effect("EnemySpawnFx", 2f, false, 1f / 60);
            Effect("MegacritEffect", .5f, false, 1f / 60);
            Effect("ExecuteEffect", .5f, false, 1f / 60);
            Effect("BloodmarkFx", .7f, false, 1f / 60);
            foreach (var guid in AssetDatabase.FindAssets("t:prefab", new[] { "Assets/GameObject" }))
            {
                var go = AssetDatabase.LoadAssetAtPath<GameObject>(AssetDatabase.GUIDToAssetPath(guid));
                if (go != null && go.GetComponent<AttackHit>() != null) Debug.Log($"HIT {go.name} shared={(bool)typeof(SharedEffect).GetMethod("Supported", F).Invoke(null, new object[] { go, true })}");
                if (go != null && (go.name.StartsWith("Megacrit") || go.name.StartsWith("Bloodmark") || go.name.StartsWith("Execute"))) Debug.Log($"DMG {go.name} shared={(bool)typeof(SharedEffect).GetMethod("Supported", F).Invoke(null, new object[] { go, false })}");
            }
        }
        catch (Exception e) { Fail(e.ToString()); }
        Debug.Log($"SharedEffectCheck {(bad == 0 ? "finished" : "FAILED")} bad={bad}");
        EditorApplication.Exit(bad == 0 ? 0 : 1);
    }
}
