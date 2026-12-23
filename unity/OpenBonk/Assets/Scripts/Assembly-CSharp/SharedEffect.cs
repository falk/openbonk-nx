using System;
using System.Collections.Generic;
using Actors.Enemies;
using Assets.Scripts.Objects.Particles___Effects.ParticleOpacity;
using Assets.Scripts.Utility;
using UnityEngine;

// One permanent copy of a one-shot effect that every use emits into. A copy per
// use meant hundreds of live particle systems in a fight, most of them holding
// one to ten particles. Create returns null for a prefab whose behaviour this
// cannot reproduce; the caller then keeps using its pool.
public class SharedEffect : MonoBehaviour
{
	private struct Part
	{
		public ParticleSystem ps;
		public Transform tf;
		public bool world;
		public Vector3 toLocal;
		public float delay, interval, lifeMin, lifeMax;
		public int min, max, repeats;
		public bool dies;
	}

	private struct Pending
	{
		public float next, end;
		public int part, left;
		public Vector3 position;
		public Quaternion rotation;
	}

	private Part[] parts;
	private Pending[] pending = new Pending[64];
	private int pendingCount;
	private float timeout;
	private float[] ends;
	private int endHead, endCount;
	private string soundId;
	private GameObject[] sounds;
	private RandomSfx[] soundPlayers;
	private float[] soundEnds;
	private int soundNext, soundLive;
	private static uint seed = 88172645;

	// The sound started by the last Spawn, or null when the spam filter muted it.
	public RandomSfx Sound { get; private set; }

	private static float Next01()
	{
		seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
		return (seed >> 8) * (1f / 16777216f);
	}

	public static SharedEffect Create(GameObject prefab, float timeout, int capacity, bool rotates)
	{
		if (prefab == null || timeout <= 0f || !Supported(prefab, rotates)) return null;
		var holder = new GameObject(prefab.name + " (shared)");
		holder.SetActive(false);
		var effect = holder.AddComponent<SharedEffect>();
		effect.timeout = timeout;
		effect.ends = new float[capacity];
		effect.BuildParts(prefab);
		effect.BuildSounds(prefab);
		holder.SetActive(true);
		return effect;
	}

	private static bool Supported(GameObject prefab, bool rotates)
	{
		int direct = 0;
		var passive = SubEmitters(prefab);
		foreach (Component c in prefab.GetComponentsInChildren<Component>(true))
		{
			if (c == null) return false;
			if (c is ParticleOpacity o)
			{
				if (o.useProjectileAutoOpacity || o.effectPlayer != null || o.particleSystems == null || (o.trails != null && o.trails.Length > 0) || (o.lines != null && o.lines.Length > 0) || (o.meshRenderer != null && o.meshRenderer.Length > 0)) return false;
				continue;
			}
			if (c is Transform || c is ParticleSystemRenderer || c is AudioSource || c is RandomSfx || c is AudioSpamFilter || c is AttackHit || c is ReturnToPool || c is EnemySpawnParticles) continue;
			if (!(c is ParticleSystem ps)) return false;
			if (!ps.gameObject.activeSelf) return false;
			var main = ps.main;
			var space = main.simulationSpace;
			if (space == ParticleSystemSimulationSpace.Custom || main.loop || main.prewarm || !main.playOnAwake || main.stopAction != ParticleSystemStopAction.None) return false;
			if (ps.trails.enabled || ps.lights.enabled || ps.trigger.enabled || ps.externalForces.enabled || ps.customData.enabled) return false;
			if (ps.transform != prefab.transform && ps.transform.localRotation != Quaternion.identity) return false;
			if (passive.Contains(ps)) continue;
			direct++;
			if (ps.inheritVelocity.enabled) return false;
			if (ps.transform != prefab.transform && ps.transform.localPosition != Vector3.zero) return false;
			// Only world space particles can take a rotation of their own.
			if (rotates && space == ParticleSystemSimulationSpace.Local && (ps.shape.enabled || ps.velocityOverLifetime.enabled || ps.forceOverLifetime.enabled || main.startSpeed.constantMax != 0f || main.startSpeed.constantMin != 0f || ps.GetComponent<ParticleSystemRenderer>().renderMode != ParticleSystemRenderMode.Billboard || ps.GetComponent<ParticleSystemRenderer>().alignment != ParticleSystemRenderSpace.View)) return false;
			var emission = ps.emission;
			if (!emission.enabled || emission.rateOverDistance.constantMax != 0f || emission.rateOverTime.mode != ParticleSystemCurveMode.Constant) return false;
			if (main.startDelay.mode != ParticleSystemCurveMode.Constant) return false;
			if (main.startLifetime.mode != ParticleSystemCurveMode.Constant && main.startLifetime.mode != ParticleSystemCurveMode.TwoConstants) return false;
			if (emission.burstCount > 1) return false;
			if (emission.burstCount == 1)
			{
				var burst = emission.GetBurst(0);
				if (burst.time != 0f || burst.cycleCount != 1 || burst.probability != 1f) return false;
				if (burst.count.mode != ParticleSystemCurveMode.Constant && burst.count.mode != ParticleSystemCurveMode.TwoConstants) return false;
			}
		}
		return direct > 0;
	}

	private static HashSet<ParticleSystem> SubEmitters(GameObject root)
	{
		var found = new HashSet<ParticleSystem>();
		foreach (var ps in root.GetComponentsInChildren<ParticleSystem>(true))
		{
			var sub = ps.subEmitters;
			if (!sub.enabled) continue;
			for (int i = 0; i < sub.subEmittersCount; i++)
				if (sub.GetSubEmitterSystem(i) is ParticleSystem child && child != null) found.Add(child);
		}
		return found;
	}

	private static bool HasDeathEmitter(ParticleSystem ps)
	{
		var sub = ps.subEmitters;
		if (sub.enabled)
			for (int i = 0; i < sub.subEmittersCount; i++) if (sub.GetSubEmitterType(i) == ParticleSystemSubEmitterType.Death) return true;
		return false;
	}

	private void BuildParts(GameObject prefab)
	{
		GameObject copy = Instantiate(prefab, transform);
		var systems = copy.GetComponentsInChildren<ParticleSystem>(true);
		var passive = SubEmitters(copy);
		var fade = copy.GetComponentInChildren<ParticleOpacity>(true);
		if (fade != null)
		{
			fadeSystems = fade.particleSystems;
			fadeAlpha = fade.defaultOpacitiesParticles;
			fadeCurve = fade.opacityCurve;
			fadeCustom = fade.customCurve;
		}
		foreach (var script in copy.GetComponentsInChildren<MonoBehaviour>(true)) DestroyImmediate(script);
		foreach (var source in copy.GetComponentsInChildren<AudioSource>(true)) DestroyImmediate(source);
		// Side by side at the origin: every system keeps its own scale.
		foreach (var ps in systems)
		{
			Transform t = ps.transform;
			Vector3 scale = ps.main.scalingMode == ParticleSystemScalingMode.Local ? t.localScale : t.lossyScale;
			t.localPosition = Vector3.zero;
			t.localRotation = Quaternion.identity;
			if (passive.Contains(ps) && t.parent.TryGetComponent(out ParticleSystem _)) continue;
			t.SetParent(transform, false);
			t.localScale = scale;
		}
		var list = new List<Part>();
		foreach (var ps in systems)
		{
			var main = ps.main;
			main.cullingMode = ParticleSystemCullingMode.AlwaysSimulate;
			main.maxParticles = (int)Mathf.Min((long)main.maxParticles * ends.Length, 4096);
			if (passive.Contains(ps)) { main.playOnAwake = false; continue; }
			var emission = ps.emission;
			var part = new Part { ps = ps, tf = ps.transform, world = main.simulationSpace == ParticleSystemSimulationSpace.World };
			Vector3 s = part.tf.localScale;
			part.toLocal = new Vector3(1f / s.x, 1f / s.y, 1f / s.z);
			part.delay = main.startDelay.constant;
			part.lifeMin = main.startLifetime.mode == ParticleSystemCurveMode.TwoConstants ? main.startLifetime.constantMin : main.startLifetime.constant;
			part.lifeMax = main.startLifetime.constantMax;
			if (part.lifeMin > part.lifeMax) (part.lifeMin, part.lifeMax) = (part.lifeMax, part.lifeMin);
			if (emission.burstCount == 1)
			{
				var count = emission.GetBurst(0).count;
				part.max = (int)count.constantMax;
				part.min = count.mode == ParticleSystemCurveMode.TwoConstants ? (int)count.constantMin : part.max;
			}
			float rate = emission.rateOverTime.constant;
			if (rate > 0f)
			{
				part.interval = 1f / rate;
				part.repeats = Mathf.CeilToInt(main.duration * rate - .001f) - 1;	// the one due at the very end never comes
				part.dies = HasDeathEmitter(ps);
			}
			else
			{
				// The pooled copy was switched off at its timeout, cutting these short.
				float age = (timeout - part.delay) * main.simulationSpeed;
				if (part.lifeMin >= age) { CutLife(ps, age / ((part.lifeMin + part.lifeMax) * .5f)); main.startLifetime = age; }
				else if (part.lifeMax > age) main.startLifetime = new ParticleSystem.MinMaxCurve(part.lifeMin, age);
			}
			emission.enabled = false;
			main.startDelay = 0f;
			main.loop = true;
			list.Add(part);
		}
		if (copy.GetComponent<ParticleSystem>() == null) DestroyImmediate(copy);
		parts = list.ToArray();
	}

	private ParticleSystem[] fadeSystems;
	private float[] fadeAlpha;
	private ParticleOpacity.EOpacityCurve fadeCurve;
	private AnimationCurve fadeCustom;
	private float opacitySetting = -1f;
	private bool hidden;

	// The game's effect opacity setting, as ParticleOpacity applies it.
	private void Fade()
	{
		var settings = SaveManager.Instance?.config?.cfVisualsSettings;
		if (settings == null || settings.particle_opacity == opacitySetting) return;
		float opacity = opacitySetting = settings.particle_opacity;
		if (fadeCurve == ParticleOpacity.EOpacityCurve.OutCirc) opacity = UnityEngine.UIElements.Experimental.Easing.OutCubic(opacity);
		else if (fadeCurve == ParticleOpacity.EOpacityCurve.Custom && fadeCustom != null) opacity = fadeCustom.Evaluate(opacity);
		hidden = opacity <= 0f;
		if (hidden) return;
		for (int i = 0; i < fadeSystems.Length; i++)
		{
			if (fadeSystems[i] == null) continue;
			var main = fadeSystems[i].main;
			var gradient = main.startColor;
			Color color = gradient.color;
			color.a = (fadeAlpha != null && i < fadeAlpha.Length ? fadeAlpha[i] : color.a) * opacity;
			gradient.color = color;
			main.startColor = gradient;
		}
	}

	// The first part of a curve, stretched to its full length.
	private static ParticleSystem.MinMaxCurve Cut(ParticleSystem.MinMaxCurve curve, float part)
	{
		if (curve.mode != ParticleSystemCurveMode.Curve || part >= 1f) return curve;
		AnimationCurve old = curve.curve;
		var keys = new List<Keyframe>();
		foreach (Keyframe k in old.keys)
			if (k.time < part) keys.Add(new Keyframe(k.time / part, k.value, k.inTangent * part, k.outTangent * part, k.inWeight, k.outWeight) { weightedMode = k.weightedMode });
		float end = old.Evaluate(part);
		// A step stays a step: an infinite slope into the last key.
		float slope = keys.Count > 0 && float.IsInfinity(keys[keys.Count - 1].outTangent) ? float.PositiveInfinity : (end - old.Evaluate(part - .001f)) * 1000f * part;
		keys.Add(new Keyframe(1f, end, slope, slope));
		return new ParticleSystem.MinMaxCurve(curve.curveMultiplier, new AnimationCurve(keys.ToArray()));
	}

	private static void CutLife(ParticleSystem ps, float part)
	{
		part = Mathf.Min(part, 1f);
		var color = ps.colorOverLifetime;
		if (color.enabled && color.color.mode == ParticleSystemGradientMode.Gradient)
		{
			Gradient old = color.color.gradient;
			var colors = new List<GradientColorKey>();
			var alphas = new List<GradientAlphaKey>();
			foreach (var k in old.colorKeys) if (k.time < part) colors.Add(new GradientColorKey(k.color, k.time / part));
			foreach (var k in old.alphaKeys) if (k.time < part) alphas.Add(new GradientAlphaKey(k.alpha, k.time / part));
			Color last = old.Evaluate(part);
			if (colors.Count == 8) colors.RemoveAt(7);
			if (alphas.Count == 8) alphas.RemoveAt(7);
			colors.Add(new GradientColorKey(last, 1f));
			alphas.Add(new GradientAlphaKey(last.a, 1f));
			var cut = new Gradient { mode = old.mode };
			cut.SetKeys(colors.ToArray(), alphas.ToArray());
			color.color = cut;
		}
		var size = ps.sizeOverLifetime;
		if (size.enabled && !size.separateAxes) size.size = Cut(size.size, part);
		var sheet = ps.textureSheetAnimation;
		if (sheet.enabled) sheet.frameOverTime = Cut(sheet.frameOverTime, part);
	}

	private void BuildSounds(GameObject prefab)
	{
		if (!prefab.TryGetComponent(out AudioSpamFilter filter) || !prefab.TryGetComponent(out RandomSfx _)) return;
		int count = Mathf.Clamp(Mathf.CeilToInt(timeout / Mathf.Max(filter.spamDelay, .02f)) + 1, 1, 16);
		sounds = new GameObject[count];
		soundPlayers = new RandomSfx[count];
		soundEnds = new float[count];
		for (int i = 0; i < count; i++)
		{
			GameObject copy = Instantiate(prefab, transform);
			for (int c = copy.transform.childCount - 1; c >= 0; c--) DestroyImmediate(copy.transform.GetChild(c).gameObject);
			foreach (var script in copy.GetComponents<MonoBehaviour>()) if (!(script is RandomSfx) && !(script is AudioSpamFilter)) DestroyImmediate(script);
			if (copy.TryGetComponent(out ParticleSystemRenderer r)) DestroyImmediate(r);
			if (copy.TryGetComponent(out ParticleSystem ps)) DestroyImmediate(ps);
			// The filter keys on the name, as for a pooled copy.
			soundId = copy.name;
			copy.SetActive(false);
			sounds[i] = copy;
			soundPlayers[i] = copy.GetComponent<RandomSfx>();
			// Each pooled copy had its own clip list; a hit writes into it.
			if (soundPlayers[i].sounds != null) soundPlayers[i].sounds = (AudioClip[])soundPlayers[i].sounds.Clone();
		}
	}

	public bool Spawn(Vector3 position) => Spawn(position, Quaternion.identity);

	public bool CanSpawn
	{
		get
		{
			float now = Time.time;
			while (endCount > 0 && now >= ends[endHead]) { endHead = endHead + 1 == ends.Length ? 0 : endHead + 1; endCount--; }
			return endCount < ends.Length;
		}
	}

	public bool Spawn(Vector3 position, Quaternion rotation)
	{
		Sound = null;
		if (!CanSpawn) return false;
		float now = Time.time;
		int tail = endHead + endCount++;
		ends[tail >= ends.Length ? tail - ends.Length : tail] = now + timeout;
		if (fadeSystems != null) Fade();
		for (int i = 0; i < parts.Length && !hidden; i++)
		{
			ref Part p = ref parts[i];
			if (p.delay <= 0f)
			{
				if (p.max > 0) Emit(ref p, position, rotation, p.min == p.max ? p.max : p.min + (int)(Next01() * (p.max - p.min + 1)), 0f);
				if (p.repeats > 0) Queue(i, p.repeats, now + p.interval, now + timeout, position, rotation);
			}
			else Queue(i, p.repeats > 0 ? p.repeats : -1, now + p.delay, now + timeout, position, rotation);
		}
		if (sounds != null && !AudioSpamFilter.IsMuted(soundId)) PlaySound(position, now);
		return true;
	}

	public AudioClip enemyHitSfx, wallHitSfx;

	public void PlayHit(bool hitEnemy)
	{
		if (Sound == null || Sound.s == null || !Sound.s.enabled) return;
		if (Sound.sounds != null && Sound.sounds.Length > 0) Sound.sounds[0] = hitEnemy ? enemyHitSfx : wallHitSfx;
		Sound.Play();
	}

	private void PlaySound(Vector3 position, float now)
	{
		int i = soundNext;
		soundNext = i + 1 == sounds.Length ? 0 : i + 1;
		GameObject go = sounds[i];
		if (soundEnds[i] > 0f) go.SetActive(false);
		else soundLive++;
		soundEnds[i] = now + timeout;
		go.transform.position = position;
		go.SetActive(true);
		Sound = soundPlayers[i];
	}

	private void Queue(int part, int left, float next, float end, Vector3 position, Quaternion rotation)
	{
		if (pendingCount == pending.Length) Array.Resize(ref pending, pending.Length * 2);
		ref Pending q = ref pending[pendingCount++];
		q.part = part; q.left = left; q.next = next; q.end = end; q.position = position; q.rotation = rotation;
	}

	private static void Emit(ref Part p, Vector3 position, Quaternion rotation, int count, float life)
	{
		if (count <= 0) return;
		var emit = new ParticleSystem.EmitParams { applyShapeToPosition = true };
		if (life > 0f) emit.startLifetime = life;
		if (p.world)
		{
			p.tf.localRotation = rotation;
			emit.position = position;
		}
		else emit.position = Vector3.Scale(position, p.toLocal);
		p.ps.Emit(emit, count);
	}

	private void LateUpdate()
	{
		if (pendingCount == 0 && soundLive == 0) return;
		float now = Time.time;
		for (int i = pendingCount - 1; i >= 0; i--)
		{
			ref Pending q = ref pending[i];
			if (now < q.next) continue;
			ref Part p = ref parts[q.part];
			if (q.left < 0)
			{
				Emit(ref p, q.position, q.rotation, p.min == p.max ? p.max : p.min + (int)(Next01() * (p.max - p.min + 1)), 0f);
				q = pending[--pendingCount];
				continue;
			}
			while (q.left > 0 && now >= q.next)
			{
				float room = q.end - q.next, life = p.lifeMin + (p.lifeMax - p.lifeMin) * Next01();
				// Something that bursts when it dies must not die early.
				Emit(ref p, q.position, q.rotation, 1, life < room || p.dies ? life : room);
				q.next += p.interval;
				q.left--;
			}
			if (q.left == 0) q = pending[--pendingCount];
		}
		if (soundLive > 0)
			for (int i = 0; i < soundEnds.Length; i++)
				if (soundEnds[i] > 0f && now >= soundEnds[i]) { soundEnds[i] = 0f; soundLive--; sounds[i].SetActive(false); }
	}
}
