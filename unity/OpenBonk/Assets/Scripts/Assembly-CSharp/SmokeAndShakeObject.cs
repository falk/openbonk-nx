using System;
using UnityEngine;
using Assets.Scripts.Objects.Pooling;
using Assets.Scripts.Utility;

public class SmokeAndShakeObject : MonoBehaviour
{
	[Range(0.5f, 3f)]
	public float shakeStrength = 1f;

	private float readyAtTime;

	private float maxDistanceToPlayer = 6400f;

	private float minSpeed = 10f;

	private float maxSpeed = 40f;

	public static Action<float> A_Impact;

	private void OnCollisionEnter(Collision other)
	{
		if (other == null || readyAtTime > MyTime.time || other.gameObject.layer == Layers.Player || other.relativeVelocity.magnitude < minSpeed || other.contactCount == 0) return;
		var contact = other.GetContact(0);
		if (EffectManager.Instance == null || EffectManager.Instance.smokeHit == null) return;
		GameObject smoke = PoolManager.Instance?.GetSmokeHit(EffectManager.Instance.smokeHit);
		if (smoke == null) return;
		smoke.transform.SetPositionAndRotation(contact.point, Quaternion.LookRotation(contact.normal));
		readyAtTime = MyTime.time + .5f;
	}
}
