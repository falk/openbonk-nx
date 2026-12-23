using System.Collections.Generic;
using Assets.Scripts.Actors;
using Assets.Scripts.Actors.Enemies;
using Assets.Scripts.Inventory.Stats;
using Assets.Scripts.Game.Combat.EnemyDebuffs;
using Assets.Scripts.Game.Combat.EnemyDebuffs.Implementations;
using Assets.Scripts.Utility;
using UnityEngine;

namespace Actors.Enemies
{
	public class EnemyMovementRb : MonoBehaviour
	{
		public enum State
		{
			Normal = 0,
			Sucked = 1,
			Charmed = 2
		}

		public Enemy enemy;

		public Rigidbody rb;

		private float nextStepTime;

		private Vector3 offsetBias;

		private Vector3 desiredVelocity;

		private Quaternion desiredRotation;
		private Quaternion lastDesiredRotation;
		private float lastDesiredYaw;
		private Quaternion lastBodyRotation;
		private float lastBodyYaw;

		private float knockbackResetSpeed = 2.5f;

		private Vector3 knockbackVelocity;

		private float randomOffset;

		private float randomGroundedCheckOffset;

		public State state;

		private float flyingKnockupVel;

		private bool canRotate = true;

		// Mirrors rb.isKinematic; only the methods below change it.
		[System.NonSerialized] public bool kinematic;

		private Quaternion bodyRotation;

		private int bodyRotationAge;

		private string ignoreTag = "Ignore";

		private bool isClimbing;

		private float nextClimbCheckTime;

		private float nextGroundedCheckTime;

		private float groundCheckInterval = 0.25f;

		private bool dashing;

		private float dashStopTime;

		private Vector3 dashDirection;

		private float dashSpeed;

		private bool isDashingWall;

		private HashSet<EDebuff> debuffs = new HashSet<EDebuff>();

		private Vector3 baseVelocity;

		private const float baseRotationSpeed = 10f;

		private float rotationSpeed = 10f;

		private Vector3 flyingOffset = Vector3.up * 1.6f;

		public float distanceToTarget;

		private bool isStationary;

		private float nextGetSpeedTime;

		private float getSpeedCooldown = 2f;

		private float storedSpeed;

		private static float knockbackConstant = 10f;

		private const float maxKnockback = 5f;

		private const float maxBossKnockback = 2.25f;

		private float maxKnockbackVelSqrBoss = 10.125f;

		private bool isBoss;

		private float knockbackResistance;

		private float lastFoundKnockbackResTime;

		private Transform suckTarget;

		private float totalSuckTime;

		private float totalSuckTimeMax = 15f;

		private float nextCheckDamageTime;

		private OpenBonkEnemyCharge customCharge;
		private OpenBonkBossHazard customHazard;
		private OpenBonkBossVolley customVolley;
		private OpenBonkEnemyWhirlwind customWhirlwind;
		private bool hasCustomIdle;

		public bool grounded { get; private set; } = true;

		private void Awake()
		{
			MyTime.A_TimeScaleChange += TimescaleVelocity;
		}

		private void OnDestroy()
		{
			MyTime.A_TimeScaleChange -= TimescaleVelocity;
			customWhirlwind?.Cancel();
		}

		private void OnDisable() { customHazard?.Cancel(); customVolley?.Cancel(); customWhirlwind?.Cancel(); }

		public void Init()
		{
			nextGetSpeedTime = 0f;
			kinematic = rb.isKinematic;
			bodyRotationAge = 0;
			grounded = true;
			state = State.Normal;
			totalSuckTime = 0f;
			if (enemy.IsImportantEnemy()) offsetBias = Vector3.zero;
			else
			{
				Vector3 direction = Random.insideUnitSphere;
				direction.y = 0f;
				offsetBias = direction.normalized * Random.Range(0.5f, 1f);
			}
			knockbackVelocity = Vector3.zero;
			rb.useGravity = !enemy.enemyData.isFlying;
			randomOffset = Random.Range(0f, 1f);
			randomGroundedCheckOffset = Random.Range(0f, 0.35f);
			nextGroundedCheckTime = MyTime.time + randomGroundedCheckOffset;
			distanceToTarget = 100f;
			dashing = false;
			debuffs.Clear();
			isBoss = enemy.IsBoss();
			float speed = enemy.GetSpeed();
			maxKnockbackVelSqrBoss = speed * speed + 5.0625f;
			totalSuckTimeMax = enemy.enemyData.maxSuckTime;
			var custom = enemy.enemyData as OpenBonkMapEnemyData;
			customCharge = custom?.charges == true ? new OpenBonkEnemyCharge() : null;
			customHazard?.Cancel();
			customHazard = custom?.hazardMaterial != null && !custom.whirlwindAttack && enemy.IsStageBoss()
				? new OpenBonkBossHazard(enemy, custom.sweepAttack, custom.hazardMaterial) : null;
			customVolley?.Cancel();
			customVolley = custom?.volleyAttack == true && enemy.IsStageBoss()
				? new OpenBonkBossVolley(enemy, custom) : null;
			customWhirlwind?.Cancel();
			customWhirlwind = custom?.whirlwindAttack == true
				? new OpenBonkEnemyWhirlwind(enemy, custom.hazardMaterial) : null;
			hasCustomIdle = custom?.hasIdle == true;
			if (custom != null) enemy.animatedMesh.ConfigureExternalPlayback(enemy.id);
		}

		public void MyFixedUpdate()
		{
			if (state == State.Sucked)
			{
				totalSuckTime += MyTime.fixedDeltaTime;
				if (totalSuckTime > totalSuckTimeMax) state = State.Normal;
			}
			if (!enemy.CanMove()) { customHazard?.Cancel(); customVolley?.Cancel(); customWhirlwind?.Cancel(); return; }
			if (MyTime.time >= nextStepTime) FindNextPosition();
			if (customCharge != null && customCharge.Step(this)) return;
			if (state == State.Normal)
			{
				customHazard?.Step();
				customVolley?.Step();
				customWhirlwind?.Step();
			}
			else
			{
				customHazard?.Cancel();
				customVolley?.Cancel();
				customWhirlwind?.Cancel();
			}
			var enemyData = enemy.enemyData;
			bool flying = enemyData.isFlying;
			float vertical = flying ? desiredVelocity.y : rb.velocity.y;
			if (flying && flyingKnockupVel > 0f)
			{
				vertical += flyingKnockupVel;
				flyingKnockupVel += Physics.gravity.y * MyTime.fixedDeltaTime;
			}
			float climbVelocity = TryClimbWall();
			if (isClimbing) vertical = climbVelocity;
			CheckGrounded(flying);
			if (knockbackVelocity != Vector3.zero)
			{
				knockbackVelocity = Vector3.Lerp(knockbackVelocity, Vector3.zero, MyTime.fixedDeltaTime * knockbackResetSpeed);
				if (knockbackVelocity.sqrMagnitude <= 1f) knockbackVelocity = Vector3.zero;
			}
			rb.velocity = new Vector3(desiredVelocity.x + knockbackVelocity.x, vertical, desiredVelocity.z + knockbackVelocity.z);
			if (hasCustomIdle)
			{
				// baseVelocity already includes speed modifiers, but not global time
				// scaling or knockback. MyTime applies slow motion to animation once.
				float pace = Mathf.Sqrt(baseVelocity.x * baseVelocity.x + baseVelocity.z * baseVelocity.z);
				bool moving = pace > .5f;
				enemy.animatedMesh.SelectClip(moving ? "walk" : "idle");
				// Hovering birds must keep flapping; walking gait follows locomotion.
				float rate = moving && !flying ? Mathf.Clamp(pace / Mathf.Max(.1f, enemyData.speed), .55f, 1.8f) : 1f;
				enemy.animatedMesh.SetPlaybackSpeed(rate);
			}
			if ((state == State.Normal || state == State.Charmed) && canRotate)
			{
				// Rotation is frozen for physics, so the body keeps what MoveRotation gave it.
				if (--bodyRotationAge <= 0)
				{
					bodyRotation = rb.rotation;
					bodyRotationAge = 16;
				}
				Quaternion rotation = bodyRotation;
				// cos(8 deg / 2) = 0.997564f: avoids two Quaternion.eulerAngles icalls per enemy per tick.
				if (Mathf.Abs(Quaternion.Dot(rotation, desiredRotation)) < 0.997564f)
				{
					rb.MoveRotation(Quaternion.Lerp(rotation, desiredRotation, MyTime.engineFixedDelta * rotationSpeed));
					bodyRotationAge = 0;
				}
			}
		}

		private float TryClimbWall()
		{
			if (nextClimbCheckTime > MyTime.time) return isClimbing ? 8f : 0f;
			if (enemy == null || enemy.collider == null || GameManager.Instance == null)
			{
				isClimbing = false;
				nextClimbCheckTime = MyTime.time + 1f + randomOffset;
				return 0f;
			}
			Vector3 direction = GetTargetPosition() - enemy.GetCenterPosition();
			direction.y = 0f;
			float radius = enemy.collider.radius;
			RaycastHit hit;
			bool found;
			if (enemy.IsImportantEnemy())
			{
				float castRadius = radius * .75f;
				found = Physics.SphereCast(enemy.GetBottomPosition() + Vector3.up * (castRadius + .1f), castRadius, direction, out hit, radius + 1f, GameManager.Instance.whatIsGround);
			}
			else
			{
				found = Physics.Raycast(enemy.GetBottomPosition() + Vector3.up * .1f, direction, out hit, radius + 1f, GameManager.Instance.whatIsGroundAndObjects);
			}
			isClimbing = found && hit.collider != null && !hit.collider.CompareTag(ignoreTag);
			nextClimbCheckTime = isClimbing ? MyTime.time + 0.06f : MyTime.time + 1f + randomOffset;
			return isClimbing ? 8f : 0f;
		}

		private void CheckGrounded(bool flying)
		{
			if (nextGroundedCheckTime > MyTime.time) return;
			if (flying)
			{
				grounded = false;
				return;
			}
			nextGroundedCheckTime = MyTime.time + randomGroundedCheckOffset + groundCheckInterval;
			grounded = GameManager.Instance != null && Physics.Raycast(enemy.GetGroundCheckPosition(), Vector3.down, 1.5f, GameManager.Instance.whatIsGroundAndObjects);
		}

		private Vector3 GetTargetPosition()
		{
			if (state == State.Sucked) return suckTarget.position;
			if (enemy.IsRunningFromPlayer()) return transform.position * 2f - enemy.target.position;
			return enemy.state == EEnemyState.FollowTarget ? enemy.followTarget.position : enemy.target.position;
		}

		public void DashStart(Vector3 dir, float dashTime, float dashSpeed)
		{
			if (rb == null) return;
			rb.isKinematic = kinematic = false;
			bodyRotationAge = 0;
			this.dashSpeed = dashSpeed;
			dashDirection = new Vector3(dir.x, 0f, dir.z).normalized;
			dashing = true;
			dashStopTime = MyTime.time + dashTime;
			if (dir != Vector3.zero) rb.MoveRotation(Quaternion.LookRotation(dir));
			isDashingWall = false;
		}

		public void SetDashDirection(Vector3 dir)
		{
			if (rb != null && dir != Vector3.zero) rb.MoveRotation(Quaternion.LookRotation(dir));
			bodyRotationAge = 0;
		}

		private void Dashing()
		{
			if (rb == null || enemy == null || enemy.collider == null || GameManager.Instance == null) return;
			float vertical = rb.velocity.y;
			float radius = enemy.collider.radius;
			float castRadius = radius * .75f;
			Vector3 targetDirection = GetTargetPosition() - enemy.GetCenterPosition();
			targetDirection.y = 0f;
			if (Physics.SphereCast(enemy.GetBottomPosition() + Vector3.up * (castRadius + .1f), castRadius,
				targetDirection.normalized, out _, radius + 1f, GameManager.Instance.whatIsGround))
			{
				isDashingWall = true;
				vertical = 15f;
			}
			else
			{
				if (isDashingWall) vertical = 10f;
				isDashingWall = false;
				if (Physics.Raycast(transform.position, Vector3.down, out RaycastHit hit, 1000f, GameManager.Instance.whatIsGround))
					dashDirection = Vector3.ProjectOnPlane(dashDirection, hit.normal).normalized;
			}
			rb.velocity = new Vector3(dashDirection.x * dashSpeed, vertical, dashDirection.z * dashSpeed);
		}

		public void StopDash()
		{
			dashing = false;
		}

		public void StopMovement()
		{
			if (kinematic) return;
			rb.isKinematic = kinematic = true;
			bodyRotationAge = 0;
		}

		public void StartMovement()
		{
			rb.isKinematic = kinematic = false;
			bodyRotationAge = 0;
		}

		private void SetVelocity(Vector3 vel, bool stunned)
		{
			if (stunned) desiredVelocity = Vector3.zero;
			else if (enemy.debuffs.ContainsKey(EDebuff.Freeze)) desiredVelocity = vel * DebuffIce.slowMultiplier;
			else desiredVelocity = vel;
			baseVelocity = desiredVelocity;
			TimescaleVelocity();
		}

		private void TimescaleVelocity()
		{
			desiredVelocity = baseVelocity * MyTime.timeScale;
			rotationSpeed = 10f * MyTime.timeScale;
		}

		public void FindNextPosition()
		{
			var data = enemy.enemyData;
			Vector3 targetPosition = GetTargetPosition();
			distanceToTarget = Vector3.Distance(targetPosition, transform.position);
			nextStepTime = GetNextStepTime(distanceToTarget);
			groundCheckInterval = GetNextGroundCheckOffset(distanceToTarget);
			float bias = distanceToTarget < 20f ? 0f : Mathf.Min(distanceToTarget * 0.4f, 50f);
			// Ranged enemies may switch from pursuit to retreat (or back) after
			// this step updates distanceToTarget. Keep that same-step transition.
			if (state != State.Sucked && data.minStayAtDistance > 0f)
				targetPosition = GetTargetPosition();
			targetPosition += offsetBias * bias;
			Vector3 direction;
			if (data.isFlying)
			{
				targetPosition += flyingOffset;
				direction = (targetPosition + Vector3.up - rb.position).normalized;
			}
			else
			{
				direction = targetPosition - rb.position;
				direction.y = 0f;
				direction.Normalize();
			}
			float speed = GetSpeed();
			bool stunned = enemy.debuffs.ContainsKey(EDebuff.Stun);
			SetVelocity(direction * speed, stunned);
			Vector3 facing = targetPosition - enemy.transform.position;
			facing.y = 0f;
			desiredRotation = facing == Vector3.zero ? Quaternion.identity : Quaternion.LookRotation(facing);
			canRotate = !stunned;
		}

		public void SetDesiredRotation(Vector3 targetPos)
		{
			Vector3 direction = targetPos - enemy.GetCenterPosition();
			direction.y = 0f;
			desiredRotation = Quaternion.LookRotation(direction);
			rb.MoveRotation(desiredRotation);
			bodyRotationAge = 0;
		}

		private float GetSpeed()
		{
			if (MyTime.time >= nextGetSpeedTime)
			{
				nextGetSpeedTime = MyTime.time + getSpeedCooldown;
				storedSpeed = enemy.GetSpeed();
			}
			return state == State.Sucked ? Mathf.Min(storedSpeed, 20f) : storedSpeed;
		}

		public void MyUpdate()
		{
		}

		public void Pause(bool isPaused)
		{
			rb.constraints = isPaused ? RigidbodyConstraints.FreezeAll : RigidbodyConstraints.FreezeRotation;
		}

		public void KnockUp(float knockbackForce)
		{
			if (kinematic || enemy.enemyData.nukeProtection) return;
			if (knockbackForce + 1f - EnemyStats.GetKnockbackResistance(enemy) * 0.5f <= 0f) return;
			float velocity = Mathf.Min(20f, knockbackForce * knockbackConstant * 0.5f);
			if (enemy.enemyData.isFlying) flyingKnockupVel = velocity;
			else
			{
				Vector3 v = rb.velocity;
				v.y = velocity;
				rb.velocity = v;
			}
		}

		public void Knockback(DamageContainer dc)
		{
			if (!kinematic && dc.knockback > 0f) Knockback(dc.direction, dc.knockback);
		}

		public void Knockback(Vector3 dir, float knockback)
		{
			float force = knockback + 1f;
			if (force <= 0f) return;
			if (MyTime.time > lastFoundKnockbackResTime)
			{
				// The shipped implementation stores fixedDeltaTime here, rather than time.
				lastFoundKnockbackResTime = MyTime.fixedDeltaTime;
				knockbackResistance = EnemyStats.GetKnockbackResistance(enemy);
			}
			force -= knockbackResistance;
			force = Mathf.Min(force, isBoss ? maxBossKnockback : maxKnockback);
			if (force <= 0f || (isBoss && knockbackVelocity.sqrMagnitude > maxKnockbackVelSqrBoss)) return;
			knockbackVelocity += dir.normalized * force * knockbackConstant;
		}

		public void Suck(Transform target)
		{
			if (state == State.Sucked || totalSuckTime >= totalSuckTimeMax) return;
			suckTarget = target;
			state = State.Sucked;
			FindNextPosition();
		}

		public void StopSuck()
		{
			state = State.Normal;
		}

		private bool CanFindNextPosition()
		{
			return MyTime.time >= nextStepTime;
		}

		private float GetNextStepTime(float distanceToTarget)
		{
			if (distanceToTarget < 20f || MyTime.finalSwarmTimer > 60f) return MyTime.time;
			if (distanceToTarget < 40f) return MyTime.time + 0.2f;
			if (distanceToTarget < 80f) return MyTime.time + 0.5f;
			if (distanceToTarget < 150f) return MyTime.time + 1f;
			return MyTime.time + (distanceToTarget < 300f ? 3f : 5f);
		}

		private float GetNextGroundCheckOffset(float distanceToTarget)
		{
			if (distanceToTarget < 20f) return 0.5f;
			if (distanceToTarget < 40f) return 0.8f;
			if (distanceToTarget < 80f) return 1.5f;
			if (distanceToTarget < 150f) return 2.5f;
			if (distanceToTarget < 300f) return 4f;
			return MyTime.time + 5f;
		}
	}
}
