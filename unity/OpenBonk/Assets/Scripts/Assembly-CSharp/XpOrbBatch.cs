using System.Runtime.InteropServices;
using Inventory__Items__Pickups.Pickups;
using UnityEngine;
using UnityEngine.Rendering;

// Every XP orb in one mesh. Each orb was a particle system of its own that only
// ever held one camera-facing sprite, and a run leaves up to 300 lying around.
[DefaultExecutionOrder(1000)]
public class XpOrbBatch : MonoBehaviour
{
	private const int Capacity = 512;

	[StructLayout(LayoutKind.Sequential)]
	private struct Vertex
	{
		public Vector3 position, normal;
		public Color32 color;
		public Vector2 uv;
	}

	private static XpOrbBatch instance;
	private XpVisuals[] orbs = new XpVisuals[Capacity];
	private int count;
	private readonly int[] order = new int[Capacity];
	private readonly float[] depth = new float[Capacity];
	private readonly Vertex[] vertices = new Vertex[Capacity * 4];
	private Mesh mesh;
	private MeshRenderer meshRenderer;
	private float size, period, frames, tileX, tileY, top;

	public static bool Add(XpVisuals orb)
	{
		if (instance == null)
		{
			var go = new GameObject("XpOrbBatch") { layer = orb.gameObject.layer };
			instance = go.AddComponent<XpOrbBatch>();
			instance.Init(orb.ps);
		}
		if (instance.count == Capacity) return false;
		orb.slot = instance.count;
		instance.orbs[instance.count++] = orb;
		return true;
	}

	public static void Remove(XpVisuals orb)
	{
		int slot = orb.slot;
		if (slot < 0) return;
		orb.slot = -1;
		if (instance == null || slot >= instance.count || instance.orbs[slot] != (object)orb) return;
		XpVisuals last = instance.orbs[--instance.count];
		instance.orbs[instance.count] = null;
		if (last != (object)orb) { instance.orbs[slot] = last; last.slot = slot; }
	}

	private void Init(ParticleSystem ps)
	{
		var main = ps.main;
		var sheet = ps.textureSheetAnimation;
		size = main.startSize.constant * .5f;
		period = main.duration;
		frames = sheet.frameOverTime.curveMultiplier * sheet.numTilesX;
		tileX = 1f / sheet.numTilesX;
		tileY = 1f / sheet.numTilesY;
		top = 1f - sheet.rowIndex * tileY;
		var indices = new ushort[Capacity * 6];
		for (int q = 0, v = 0, i = 0; q < Capacity; q++, v += 4)
		{
			indices[i++] = (ushort)v; indices[i++] = (ushort)(v + 1); indices[i++] = (ushort)(v + 2);
			indices[i++] = (ushort)(v + 2); indices[i++] = (ushort)(v + 3); indices[i++] = (ushort)v;
		}
		mesh = new Mesh { name = "XpOrbs" };
		mesh.MarkDynamic();
		mesh.SetVertexBufferParams(vertices.Length,
			new VertexAttributeDescriptor(VertexAttribute.Position, VertexAttributeFormat.Float32, 3),
			new VertexAttributeDescriptor(VertexAttribute.Normal, VertexAttributeFormat.Float32, 3),
			new VertexAttributeDescriptor(VertexAttribute.Color, VertexAttributeFormat.UNorm8, 4),
			new VertexAttributeDescriptor(VertexAttribute.TexCoord0, VertexAttributeFormat.Float32, 2));
		mesh.SetIndexBufferParams(indices.Length, IndexFormat.UInt16);
		mesh.SetIndexBufferData(indices, 0, 0, indices.Length);
		mesh.subMeshCount = 1;
		var source = ps.GetComponent<ParticleSystemRenderer>();
		gameObject.AddComponent<MeshFilter>().sharedMesh = mesh;
		meshRenderer = gameObject.AddComponent<MeshRenderer>();
		meshRenderer.sharedMaterial = source.sharedMaterial;
		meshRenderer.shadowCastingMode = source.shadowCastingMode;
		meshRenderer.receiveShadows = source.receiveShadows;
		meshRenderer.lightProbeUsage = LightProbeUsage.Off;
		meshRenderer.reflectionProbeUsage = ReflectionProbeUsage.Off;
		meshRenderer.motionVectorGenerationMode = MotionVectorGenerationMode.ForceNoMotion;
		meshRenderer.allowOcclusionWhenDynamic = false;
		meshRenderer.enabled = false;
	}

	private void LateUpdate()
	{
		if (count == 0) { if (meshRenderer.enabled) meshRenderer.enabled = false; return; }
		PlayerCamera playerCamera = PlayerCamera.Instance;
		if (playerCamera == null || playerCamera.camera == null) return;
		Draw(playerCamera.camera.transform, Time.time);
	}

	private void Draw(Transform view, float now)
	{
		Vector3 eye = view.position;
		Quaternion q = view.rotation;
		Vector3 f = q * Vector3.forward, r = q * Vector3.right, u = q * Vector3.up;
		// Far to near, skipping what lies behind the camera.
		int shown = 0;
		for (int i = 0; i < count; i++)
		{
			Vector3 p = orbs[i].pickup.at;
			float d = (p.x - eye.x) * f.x + (p.y - eye.y) * f.y + (p.z - eye.z) * f.z;
			if (d < -2f) continue;
			int k = shown++;
			while (k > 0 && depth[k - 1] < d) { depth[k] = depth[k - 1]; order[k] = order[k - 1]; k--; }
			depth[k] = d;
			order[k] = i;
		}
		if (shown == 0) { if (meshRenderer.enabled) meshRenderer.enabled = false; return; }
		float minX = float.MaxValue, minY = minX, minZ = minX, maxX = float.MinValue, maxY = maxX, maxZ = maxX;
		for (int k = 0, v = 0; k < shown; k++, v += 4)
		{
			XpVisuals orb = orbs[order[k]];
			Vector3 p = orb.pickup.at;
			if (p.x < minX) minX = p.x; if (p.x > maxX) maxX = p.x;
			if (p.y < minY) minY = p.y; if (p.y > maxY) maxY = p.y;
			if (p.z < minZ) minZ = p.z; if (p.z > maxZ) maxZ = p.z;
			float s = size * orb.scale;
			float rx = r.x * s, ry = r.y * s, rz = r.z * s, ux = u.x * s, uy = u.y * s, uz = u.z * s;
			float phase = (now - orb.born) / period;
			phase -= (int)phase;
			float left = (int)(phase * frames) * tileX;
			for (int c = 0; c < 4; c++)
			{
				ref Vertex vert = ref vertices[v + c];
				float a = c >= 2 ? 1f : -1f, b = c == 1 || c == 2 ? 1f : -1f;
				vert.position.x = p.x + rx * a + ux * b;
				vert.position.y = p.y + ry * a + uy * b;
				vert.position.z = p.z + rz * a + uz * b;
				vert.normal.x = -f.x; vert.normal.y = -f.y; vert.normal.z = -f.z;
				vert.color = orb.color;
				vert.uv.x = c >= 2 ? left + tileX : left;
				vert.uv.y = b > 0f ? top : top - tileY;
			}
		}
		var bounds = new Bounds();
		bounds.SetMinMax(new Vector3(minX - 1.5f, minY - 1.5f, minZ - 1.5f), new Vector3(maxX + 1.5f, maxY + 1.5f, maxZ + 1.5f));
		const MeshUpdateFlags quiet = MeshUpdateFlags.DontValidateIndices | MeshUpdateFlags.DontRecalculateBounds | MeshUpdateFlags.DontResetBoneBounds | MeshUpdateFlags.DontNotifyMeshUsers;
		mesh.SetVertexBufferData(vertices, 0, 0, shown * 4, 0, quiet);
		mesh.SetSubMesh(0, new SubMeshDescriptor(0, shown * 6) { bounds = bounds, vertexCount = shown * 4 }, quiet);
		mesh.bounds = bounds;
		if (!meshRenderer.enabled) meshRenderer.enabled = true;
	}

	private void OnDestroy()
	{
		if (instance == this) instance = null;
		if (mesh != null) Destroy(mesh);
	}
}
