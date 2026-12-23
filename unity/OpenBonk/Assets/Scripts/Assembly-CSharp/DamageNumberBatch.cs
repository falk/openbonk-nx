using System.Collections.Generic;
using System.Runtime.InteropServices;
using TMPro;
using UnityEngine;
using UnityEngine.Rendering;

// Every floating damage number in one mesh. A text object per number rebuilt
// and uploaded its own mesh each frame while it grew. Glyph shapes come from
// the original prefab's text component, so the look is the same.
public class DamageNumberBatch : MonoBehaviour
{
	private const int MaxChars = 16;
	private const float BakeSize = 24f, Lifetime = .9f;

	private struct Glyph
	{
		public bool ok, visible;
		public float x0, y0, x1, y1, u0, v0, u1, v1, w, advance;
	}

	private struct Number
	{
		public Vector3 position, moveDir;
		public float end, speed, scale, desired, left, size;
		public Color32 color;
		public int length;
	}

	[StructLayout(LayoutKind.Sequential)]
	private struct Vertex
	{
		public Vector3 position, normal;
		public Color32 color;
		public Vector4 uv;
	}

	private Number[] numbers;
	private int[] glyphOf;
	private int[] free;
	private int freeCount, live, drawn;
	private Glyph[] glyphs = new Glyph[64];
	private int glyphCount;
	private readonly int[] ascii = new int[128];
	private Dictionary<char, int> other;
	private Vertex[] vertices;
	private Mesh mesh;
	private MeshRenderer meshRenderer;
	private TextMeshProUGUI source;
	private float baseScale;

	public static DamageNumberBatch Create(GameObject prefab, Transform parent, int capacity)
	{
		if (prefab == null || parent == null) return null;
		GameObject text = Instantiate(prefab, parent);
		var number = text.GetComponent<DamageNumbers>();
		if (number == null || number.damageText == null) { Destroy(text); return null; }
		var go = new GameObject("DamageNumberBatch") { layer = text.layer };
		var batch = go.AddComponent<DamageNumberBatch>();
		batch.Init(text, number.damageText, parent.GetComponentInParent<Canvas>(), capacity);
		return batch;
	}

	private void Init(GameObject text, TextMeshProUGUI tmp, Canvas canvas, int capacity)
	{
		source = tmp;
		baseScale = text.transform.localScale.x;
		source.fontSize = BakeSize;
		numbers = new Number[capacity];
		glyphOf = new int[capacity * MaxChars];
		free = new int[capacity];
		for (int i = 0; i < capacity; i++) free[i] = capacity - 1 - i;
		freeCount = capacity;
		int quads = capacity * MaxChars;
		vertices = new Vertex[quads * 4];
		var indices = new ushort[quads * 6];
		for (int q = 0, v = 0, i = 0; q < quads; q++, v += 4)
		{
			indices[i++] = (ushort)v; indices[i++] = (ushort)(v + 1); indices[i++] = (ushort)(v + 2);
			indices[i++] = (ushort)(v + 2); indices[i++] = (ushort)(v + 3); indices[i++] = (ushort)v;
		}
		mesh = new Mesh { name = "DamageNumbers" };
		mesh.MarkDynamic();
		mesh.SetVertexBufferParams(vertices.Length,
			new VertexAttributeDescriptor(VertexAttribute.Position, VertexAttributeFormat.Float32, 3),
			new VertexAttributeDescriptor(VertexAttribute.Normal, VertexAttributeFormat.Float32, 3),
			new VertexAttributeDescriptor(VertexAttribute.Color, VertexAttributeFormat.UNorm8, 4),
			new VertexAttributeDescriptor(VertexAttribute.TexCoord0, VertexAttributeFormat.Float32, 4));
		mesh.SetIndexBufferParams(indices.Length, IndexFormat.UInt16);
		mesh.SetIndexBufferData(indices, 0, 0, indices.Length);
		mesh.subMeshCount = 1;
		gameObject.AddComponent<MeshFilter>().sharedMesh = mesh;
		meshRenderer = gameObject.AddComponent<MeshRenderer>();
		meshRenderer.sharedMaterial = source.fontSharedMaterial;
		meshRenderer.shadowCastingMode = ShadowCastingMode.Off;
		meshRenderer.receiveShadows = false;
		meshRenderer.lightProbeUsage = LightProbeUsage.Off;
		meshRenderer.reflectionProbeUsage = ReflectionProbeUsage.Off;
		meshRenderer.motionVectorGenerationMode = MotionVectorGenerationMode.ForceNoMotion;
		meshRenderer.allowOcclusionWhenDynamic = false;
		if (canvas != null) { meshRenderer.sortingLayerID = canvas.sortingLayerID; meshRenderer.sortingOrder = canvas.sortingOrder; }
		meshRenderer.enabled = false;
		const string common = "0123456789,.-KMBCRITEGA!";
		for (int i = 0; i < common.Length; i++) GlyphIndex(common[i]);
		text.SetActive(false);
	}

	private int GlyphIndex(char c)
	{
		int index;
		if (c < 128) { if ((index = ascii[c]) != 0) return index; }
		else if (other != null && other.TryGetValue(c, out index)) return index;
		if (glyphCount + 1 >= glyphs.Length) System.Array.Resize(ref glyphs, glyphs.Length * 2);
		index = ++glyphCount;
		glyphs[index] = Bake(c);
		if (c < 128) ascii[c] = index;
		else (other ??= new Dictionary<char, int>())[c] = index;
		return index;
	}

	private Glyph Bake(char c)
	{
		var glyph = new Glyph();
		// Markup and line control need the real text component.
		if (c < ' ' || c == '<' || c == '\\') return glyph;
		source.text = c.ToString();
		source.ForceMeshUpdate(true, true);
		TMP_TextInfo info = source.textInfo;
		if (info == null || info.characterCount < 1) return glyph;
		TMP_CharacterInfo ch = info.characterInfo[0];
		if (ch.materialReferenceIndex != 0 || ch.elementType != TMP_TextElementType.Character) return glyph;
		glyph.ok = c == ' ' || ch.character == c;
		glyph.visible = ch.isVisible;
		glyph.advance = ch.xAdvance - ch.origin;
		if (!ch.isVisible) return glyph;
		glyph.x0 = ch.vertex_BL.position.x - ch.origin; glyph.y0 = ch.vertex_BL.position.y;
		glyph.x1 = ch.vertex_TR.position.x - ch.origin; glyph.y1 = ch.vertex_TR.position.y;
		glyph.u0 = ch.vertex_BL.uv.x; glyph.v0 = ch.vertex_BL.uv.y;
		glyph.u1 = ch.vertex_TR.uv.x; glyph.v1 = ch.vertex_TR.uv.y;
		glyph.w = (ch.style & FontStyles.Bold) != 0 && !ch.isUsingAlternateTypeface ? -ch.scale : ch.scale;
		return glyph;
	}

	public bool Full => freeCount == 0;

	// False when a character needs the original text object.
	public bool Show(string text, Color color, Vector3 position, int textSize)
	{
		int length = text == null ? 0 : text.Length;
		if (length > MaxChars) return false;
		if (freeCount == 0) return true;
		int slot = free[freeCount - 1], at = slot * MaxChars;
		float width = 0f;
		for (int i = 0; i < length; i++)
		{
			int index = GlyphIndex(text[i]);
			if (!glyphs[index].ok) return false;
			glyphOf[at + i] = index;
			width += glyphs[index].advance;
		}
		freeCount--;
		live++;
		drawn++;
		ref Number n = ref numbers[slot];
		n.length = length + 1;
		n.size = textSize / BakeSize;
		n.left = width * -.5f;
		n.color = color.linear;
		n.position = position;
		n.end = Time.time + Lifetime;
		n.speed = 8f;
		n.desired = 5f;
		n.scale = baseScale * .1f;
		Vector3 random = Random.insideUnitSphere;
		n.moveDir = Vector3.up + (random + (PlayerCamera.Instance.transform.position - position).normalized);
		return true;
	}

	// A hidden number still takes its random draw and its place in the pool.
	public void Suppress()
	{
		if (freeCount == 0) return;
		int slot = free[--freeCount];
		live++;
		_ = Random.insideUnitSphere;
		numbers[slot].length = -1;
		numbers[slot].end = Time.time + Lifetime;
	}

	private void LateUpdate()
	{
		if (live == 0) return;
		float now = Time.time;
		if (drawn == 0)
		{
			for (int i = 0; i < numbers.Length; i++)
				if (numbers[i].length != 0 && now >= numbers[i].end) { numbers[i].length = 0; free[freeCount++] = i; live--; }
			return;
		}
		float dt = Time.deltaTime;
		float slow = Mathf.Clamp01(dt * 6f), grow = Mathf.Clamp01(dt * 10f), settle = Mathf.Clamp01(dt * 4f);
		PlayerCamera playerCamera = PlayerCamera.Instance;
		if (playerCamera == null) return;
		Vector3 eye = playerCamera.transform.position;
		Vertex[] vs = vertices;
		int count = 0;
		float minX = float.MaxValue, minY = minX, minZ = minX, maxX = float.MinValue, maxY = maxX, maxZ = maxX;
		for (int slot = 0; slot < numbers.Length; slot++)
		{
			ref Number n = ref numbers[slot];
			if (n.length == 0) continue;
			if (now >= n.end)
			{
				if (n.length > 0) drawn--;
				n.length = 0;
				free[freeCount++] = slot;
				live--;
				continue;
			}
			if (n.length < 0) continue;
			float step = dt * n.speed;
			float px = n.position.x += n.moveDir.x * step, py = n.position.y += n.moveDir.y * step, pz = n.position.z += n.moveDir.z * step;
			n.speed += (.02f - n.speed) * slow;
			n.scale += (baseScale * n.desired - n.scale) * grow;
			n.desired += (1f - n.desired) * settle;
			// LookRotation(position - eye), written out.
			float fx = px - eye.x, fy = py - eye.y, fz = pz - eye.z;
			float flat = fx * fx + fz * fz, d = flat + fy * fy;
			if (d < 1e-10f || flat < 1e-10f) continue;
			float inv = 1f / Mathf.Sqrt(d), invFlat = 1f / Mathf.Sqrt(flat);
			fx *= inv; fy *= inv; fz *= inv;
			float s = n.scale * n.size, rx = fz, rz = -fx;
			float toRight = s * invFlat / inv;
			rx *= toRight; rz *= toRight;
			// up = forward x right
			float ux = fy * rz, uy = fz * rx - fx * rz, uz = -fy * rx;
			if (px < minX) minX = px; if (px > maxX) maxX = px;
			if (py < minY) minY = py; if (py > maxY) maxY = py;
			if (pz < minZ) minZ = pz; if (pz > maxZ) maxZ = pz;
			float pen = n.left;
			for (int i = slot * MaxChars, last = i + n.length - 1; i < last; i++)
			{
				ref Glyph g = ref glyphs[glyphOf[i]];
				if (g.visible)
				{
					float x0 = pen + g.x0, x1 = pen + g.x1, w = g.w * s;
					float ax = px + rx * x0, az = pz + rz * x0, bx = px + rx * x1, bz = pz + rz * x1;
					for (int k = 0; k < 4; k++)
					{
						ref Vertex v = ref vs[count + k];
						bool right = k >= 2, top = k == 1 || k == 2;
						float y = top ? g.y1 : g.y0;
						v.position.x = (right ? bx : ax) + ux * y;
						v.position.y = py + uy * y;
						v.position.z = (right ? bz : az) + uz * y;
						v.normal.x = -fx; v.normal.y = -fy; v.normal.z = -fz;
						v.color = n.color;
						v.uv.x = right ? g.u1 : g.u0; v.uv.y = top ? g.v1 : g.v0; v.uv.z = 0f; v.uv.w = w;
					}
					count += 4;
				}
				pen += g.advance;
			}
		}
		if (count == 0) { if (meshRenderer.enabled) meshRenderer.enabled = false; return; }
		var bounds = new Bounds();
		bounds.SetMinMax(new Vector3(minX - 8f, minY - 8f, minZ - 8f), new Vector3(maxX + 8f, maxY + 8f, maxZ + 8f));
		const MeshUpdateFlags quiet = MeshUpdateFlags.DontValidateIndices | MeshUpdateFlags.DontRecalculateBounds | MeshUpdateFlags.DontResetBoneBounds | MeshUpdateFlags.DontNotifyMeshUsers;
		mesh.SetVertexBufferData(vs, 0, 0, count, 0, quiet);
		mesh.SetSubMesh(0, new SubMeshDescriptor(0, count / 4 * 6) { bounds = bounds, vertexCount = count }, quiet);
		mesh.bounds = bounds;
		if (!meshRenderer.enabled) meshRenderer.enabled = true;
	}

	private void OnDestroy()
	{
		if (mesh != null) Destroy(mesh);
	}
}
