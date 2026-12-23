using UnityEngine;

// A changed graphic makes Unity rebuild every batch of its canvas. HUD parts that
// change all the time get their own nested canvas, so the static rest is left alone.
internal static class HudCanvas
{
	internal static void Split(Component part)
	{
		if (part == null || part.GetComponent<Canvas>() != null) return;
		Canvas parent = part.GetComponentInParent<Canvas>(true);
		if (parent == null) return;
		AdditionalCanvasShaderChannels channels = parent.additionalShaderChannels;
		part.gameObject.AddComponent<Canvas>().additionalShaderChannels = channels;
	}
}
