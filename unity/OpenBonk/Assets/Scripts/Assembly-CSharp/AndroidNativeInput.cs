using System;
using UnityEngine;
using UnityEngine.EventSystems;

/// <summary>
/// Native Unity Input Manager fallback for builds where the Rewired runtime
/// cannot provide a player. Axis names and the default keyboard bindings come
/// from the recovered MainMenu Rewired maps and ProjectSettings/InputManager.
/// </summary>
public static class AndroidNativeInput
{
	internal static bool SwapMenuButtons => SaveManager.Instance != null && SaveManager.Instance.config != null && SaveManager.Instance.config.cfControlSettings != null && SaveManager.Instance.config.cfControlSettings.swap_menu_ab != 0;

	internal static bool MenuButtonPressed(bool submit, bool swap, Func<KeyCode, bool> query)
	{
		if (submit) return query(KeyCode.E) || query(KeyCode.Space) || query(KeyCode.Return) || query(KeyCode.KeypadEnter) || query(swap ? KeyCode.JoystickButton1 : KeyCode.JoystickButton0) || query(KeyCode.JoystickButton2);
		return query(KeyCode.Escape) || query(swap ? KeyCode.JoystickButton0 : KeyCode.JoystickButton1);
	}
	private const string HorizontalAxis = "Horizontal";
	private const string ChestHorizontalAxis = "NativeChestHorizontal";
	private static bool restrictChestHorizontal;
	// Rewired's observed Xbox profile applies a circular dead zone before
	// scaling both axes together. Keep keyboard axes separate from the stick.
	internal static Vector2 ApplyMoveStickDeadZone(Vector2 raw)
	{
		float magnitude = raw.magnitude;
		const float deadZone = .25f;
		if (magnitude <= deadZone) return Vector2.zero;
		float scale = (magnitude - deadZone) / ((1f - deadZone) * magnitude);
		return new Vector2(Mathf.Clamp(raw.x * scale, -1f, 1f), Mathf.Clamp(raw.y * scale, -1f, 1f));
	}
	internal static float CombineMoveAxis(float keyboard, float stick) => Mathf.Abs(keyboard) >= Mathf.Abs(stick) ? keyboard : stick;
	internal static float ResolveUiAxis(string axis, bool nativeAxes, Vector2 nativeMove,
		Func<KeyCode, bool> key, Func<string, float> legacy)
	{
		bool horizontal = axis == HorizontalAxis || axis == ChestHorizontalAxis;
		if (!horizontal && axis != "Vertical") return legacy(axis);
		float device = horizontal ? nativeMove.x : nativeMove.y;
		if (!nativeAxes) return CombineMoveAxis(legacy(axis), device);
		// Once Android supplies axes, do not mix in a stale or mis-mapped Unity
		// joystick axis. Keep keyboard navigation and the chest's A/D restriction.
		bool positive = horizontal ? key(KeyCode.RightArrow) : key(KeyCode.UpArrow);
		bool negative = horizontal ? key(KeyCode.LeftArrow) : key(KeyCode.DownArrow);
		if (axis != ChestHorizontalAxis)
		{
			positive |= key(horizontal ? KeyCode.D : KeyCode.W);
			negative |= key(horizontal ? KeyCode.A : KeyCode.S);
		}
		return CombineMoveAxis((positive ? 1f : 0f) - (negative ? 1f : 0f), device);
	}
	internal static float UiAxis(string axis) => ResolveUiAxis(axis, AndroidDeviceInput.HasControllerAxes,
		AndroidDeviceInput.Move, KeyHeld, AxisRaw);
#if UNITY_ANDROID && !UNITY_EDITOR
	private static Vector2 MoveStick() => moveStick;
#else
	private static Vector2 MoveStick() => ReadMoveStick();
#endif
	private static Vector2 ReadMoveStick()
	{
		var legacy = ApplyMoveStickDeadZone(new Vector2(Input.GetAxisRaw("NativeStickMoveHorizontal"), Input.GetAxisRaw("NativeStickMoveVertical")));
		return new Vector2(CombineMoveAxis(legacy.x, AndroidDeviceInput.Move.x), CombineMoveAxis(legacy.y, AndroidDeviceInput.Move.y));
	}

	internal static void RefreshChestHorizontalNavigation(bool chestOpen, bool allowAD)
	{
		restrictChestHorizontal = chestOpen && !allowAD;
		var eventSystem = EventSystem.current;
		var module = eventSystem != null ? eventSystem.GetComponent<StandaloneInputModule>() : null;
		if (module != null) module.horizontalAxis = restrictChestHorizontal ? ChestHorizontalAxis : HorizontalAxis;
	}
	// Sample both physical representations together: some Android pads emit
	// a trigger button as well as an axis, at different points in the travel.
	private sealed class TriggerState
	{
		public bool held, down, up;
		private bool analogHeld;
		public void Sample(bool digital, float analog)
		{
			analogHeld = analogHeld ? analog > 0.4f : analog >= 0.5f;
			bool next = digital || analogHeld;
			down = next && !held;
			up = !next && held;
			held = next;
		}
	}

	private static readonly TriggerState aimTrigger = new TriggerState();
	private static readonly TriggerState mapTrigger = new TriggerState();
	private static readonly TriggerState jumpButton = new TriggerState();
	private static readonly TriggerState physicalJumpButton = new TriggerState();
	private static readonly TriggerState interactButton = new TriggerState();
	private static readonly TriggerState slideButton = new TriggerState();
	private static readonly TriggerState resetButton = new TriggerState();
	private static readonly TriggerState wallrunButton = new TriggerState();

	private static int lastTouchCount;

	// The seven gameplay actions as tables, so the once-per-frame sampling compares no
	// strings. Same order as AndroidControllerBindings.Actions.
	private const int JumpAction = 0, AimAction = 3, WallrunAction = 6;
	private static readonly string[] actionNames = { "Jump", "Interact", "Slide", "Aim", "QuickReset", "MapOverlay", "Wallrun" };
	private static readonly KeyCode[] actionKeys = { KeyCode.Space, KeyCode.E, KeyCode.LeftControl, KeyCode.Mouse1, KeyCode.R, KeyCode.Tab, KeyCode.None };
	private static readonly int[] actionPad = { 0, 2, 1, 3, -1, 7, -1 }, actionPad2 = { 5, -1, 4, 6, -1, -1, -1 }, actionAnalog = { -1, -1, -1, 6, -1, 7, -1 };
	private static readonly TriggerState[] actionStates = { jumpButton, interactButton, slideButton, aimTrigger, resetButton, mapTrigger, wallrunButton };
	private static readonly int[] bound = new int[7];	// -1: no override
	private static int boundVersion = -1;

	private static bool PadHeld(int button, int consumed)
	{
		return button >= 0 && (button > 7 || (consumed & (1 << button)) == 0) && Input.GetKey((KeyCode)((int)KeyCode.JoystickButton0 + button));
	}

	internal static void SampleTriggers()
	{
		AndroidDeviceInput.Sample();
		int touchCount = Input.touchCount;
		bool touch = touchCount > 0 || lastTouchCount > 0;
		if (touch)
		{
			AndroidTouchInput.Sample();
			lastTouchCount = touchCount;
		}
		float left = Input.GetAxisRaw("NativeAimTrigger"), right = Input.GetAxisRaw("NativeMapTrigger");
		AndroidControllerActivators.Sample(left, right);
		int consumed = AndroidControllerActivators.ConsumedMask;
		if (boundVersion != AndroidControllerBindings.Version || boundVersion < 1) boundVersion = AndroidControllerBindings.Fill(bound);
		for (int i = 0; i < 7; i++)
		{
			string name = actionNames[i];
			int button = bound[i];
			bool held;
			if (i == AimAction && AndroidDeviceInput.MouseCaptured) held = AndroidDeviceInput.MouseAim;
			else held = i != WallrunAction && Input.GetKey(actionKeys[i]);
			if (!held) held = button != -1 ? PadHeld(button, consumed) : PadHeld(actionPad[i], consumed) || PadHeld(actionPad2[i], consumed);
			if (!held && consumed != 0) held = AndroidControllerActivators.Held(name);
			int axis = button != -1 ? button : actionAnalog[i];
			float analog = axis == 6 && (consumed & 64) == 0 ? left : axis == 7 && (consumed & 128) == 0 ? right : 0f;
			if (i == JumpAction) physicalJumpButton.Sample(held, analog);
			TriggerState state = actionStates[i];
			bool wasHeld = state.held;
			state.Sample(held || (touch && AndroidTouchInput.Held(name)), analog);
			// Preserve a tap that began and ended between two input samples.
			if (touch && !wasHeld && !state.held && AndroidTouchInput.Down(name) && AndroidTouchInput.Up(name))
				state.down = state.up = true;
		}
#if UNITY_ANDROID && !UNITY_EDITOR
		moveStick = ReadMoveStick();
#endif
	}
	private static Vector2 moveStick;

	internal static bool PhysicalJumpDown => physicalJumpButton.down;
	internal static bool PhysicalJumpHeld => physicalJumpButton.held;

	private static TriggerState SampledAction(string action)
	{
		if (Matches(action, "Aim")) return aimTrigger;
		if (Matches(action, "MapOverlay")) return mapTrigger;
		if (Matches(action, "Jump", "Jump Bhop")) return jumpButton;
		if (Matches(action, "Interact")) return interactButton;
		if (Matches(action, "Slide")) return slideButton;
		if (Matches(action, "QuickReset")) return resetButton;
		if (Matches(action, "Wallrun")) return wallrunButton;
		return null;
	}
	public static float GetAxis(string action)
	{
		if (Matches(action, "Move Horizontal"))
		{
			return CombineMoveAxis(CombineMoveAxis(Input.GetAxis("NativeMoveHorizontal"), MoveStick().x), AndroidTouchInput.Move.x);
		}
		if (Matches(action, "UIHorizontal"))
		{
			#if UNITY_ANDROID && !UNITY_EDITOR
			return UiAxis(restrictChestHorizontal ? ChestHorizontalAxis : HorizontalAxis);
			#else
			return Input.GetAxis(restrictChestHorizontal ? ChestHorizontalAxis : HorizontalAxis);
			#endif
		}
		if (Matches(action, "Move Vertical"))
		{
			return CombineMoveAxis(CombineMoveAxis(Input.GetAxis("NativeMoveVertical"), MoveStick().y), AndroidTouchInput.Move.y);
		}
		if (Matches(action, "UIVertical"))
		{
			#if UNITY_ANDROID && !UNITY_EDITOR
			return UiAxis("Vertical");
			#else
			return Input.GetAxis("Vertical");
			#endif
		}
		if (Matches(action, "Look Horizontal"))
		{
			return CombineMoveAxis(AndroidDeviceInput.HasControllerLook ? AndroidDeviceInput.Look.x : Input.GetAxis("ControllerLookHorizontal"), AndroidTouchInput.Look.x);
		}
		if (Matches(action, "Look Vertical"))
		{
			return CombineMoveAxis(AndroidDeviceInput.HasControllerLook ? AndroidDeviceInput.Look.y : Input.GetAxis("ControllerLookVertical"), -AndroidTouchInput.Look.y);
		}
		return 0f;
	}

	public static bool GetButton(string action)
	{
#if UNITY_ANDROID && !UNITY_EDITOR
		if (AndroidControllerBindings.IsListening && IsMenuAction(action)) return false;
		if (Matches(action, "UISubmit") && Input.GetKey(KeyCode.JoystickButton10)) return false;
		var sampled = SampledAction(action); if (sampled != null) return sampled.held;
#endif
		return IsButtonPressed(action, KeyHeld, KeyHeld);
	}

	public static bool GetButtonDown(string action)
	{
#if UNITY_ANDROID && !UNITY_EDITOR
		if (AndroidControllerBindings.IsListening && IsMenuAction(action)) return false;
		if (Matches(action, "UISubmit") && Input.GetKeyDown(KeyCode.JoystickButton10)) return false;
		var sampled = SampledAction(action); if (sampled != null) return sampled.down;
#endif
		return IsButtonPressed(action, KeyDown, KeyDown);
	}

	public static bool GetButtonUp(string action)
	{
#if UNITY_ANDROID && !UNITY_EDITOR
		if (AndroidControllerBindings.IsListening && IsMenuAction(action)) return false;
		if (Matches(action, "UISubmit") && Input.GetKeyUp(KeyCode.JoystickButton10)) return false;
		var sampled = SampledAction(action); if (sampled != null) return sampled.up;
#endif
		return IsButtonPressed(action, KeyUp, KeyUp);
	}

	private static bool IsButtonPressed(string action, Func<KeyCode, bool> keyQuery, Func<KeyCode, bool> joystickQuery)
	{
		if (string.IsNullOrEmpty(action))
		{
			return false;
		}

		if (Matches(action, "Jump", "Jump Bhop"))
		{
			return keyQuery(KeyCode.Space) || Gamepad(action, joystickQuery, KeyCode.JoystickButton0, KeyCode.JoystickButton5);
		}
		if (Matches(action, "UISubmit"))
		{
			// Match the Submit axis used by Unity's StandaloneInputModule. Some
			// menu buttons also read this action directly instead of OnSubmit.
			return keyQuery(KeyCode.E) || keyQuery(KeyCode.Space) || keyQuery(KeyCode.Return) || keyQuery(KeyCode.KeypadEnter) || joystickQuery(SwapMenuButtons ? KeyCode.JoystickButton1 : KeyCode.JoystickButton0) || joystickQuery(KeyCode.JoystickButton2);
		}
		if (Matches(action, "Interact"))
		{
			return keyQuery(KeyCode.E) || Gamepad(action, joystickQuery, KeyCode.JoystickButton2);
		}
		if (Matches(action, "Slide"))
		{
			return keyQuery(KeyCode.LeftControl) || Gamepad(action, joystickQuery, KeyCode.JoystickButton1, KeyCode.JoystickButton4);
		}
		if (Matches(action, "Aim"))
		{
			return (AndroidDeviceInput.MouseCaptured ? AndroidDeviceInput.MouseAim : keyQuery(KeyCode.Mouse1)) || Gamepad(action, joystickQuery, KeyCode.JoystickButton3, KeyCode.JoystickButton6);
		}
		if (Matches(action, "Ability"))
		{
			return keyQuery(KeyCode.LeftShift);
		}
		if (Matches(action, "QuickReset"))
		{
			return keyQuery(KeyCode.R) || Gamepad(action, joystickQuery);
		}
		if (Matches(action, "Wallrun")) return Gamepad(action, joystickQuery);
		if (Matches(action, "MapOverlay"))
		{
			return keyQuery(KeyCode.Tab) || Gamepad(action, joystickQuery, KeyCode.JoystickButton7);
		}
		if (Matches(action, "UICancel"))
		{
			return keyQuery(KeyCode.Escape) || joystickQuery(SwapMenuButtons ? KeyCode.JoystickButton0 : KeyCode.JoystickButton1);
		}
		if (Matches(action, "UIAbort"))
		{
			return keyQuery(KeyCode.Escape) || joystickQuery(KeyCode.JoystickButton10);
		}
		if (Matches(action, "UIShoulderLeft"))
		{
			return joystickQuery(KeyCode.JoystickButton4);
		}
		if (Matches(action, "UIShoulderRight"))
		{
			return joystickQuery(KeyCode.JoystickButton5);
		}
		return false;
	}

	private static bool Gamepad(string action, Func<KeyCode, bool> query, KeyCode first = KeyCode.None, KeyCode second = KeyCode.None)
	{
		if (AndroidControllerBindings.TryGet(action, out int button)) return button >= 0 && !AndroidControllerActivators.Consumes(button) && query((KeyCode)((int)KeyCode.JoystickButton0 + button));
		return first != KeyCode.None && !AndroidControllerActivators.Consumes((int)first - (int)KeyCode.JoystickButton0) && query(first)
			|| second != KeyCode.None && !AndroidControllerActivators.Consumes((int)second - (int)KeyCode.JoystickButton0) && query(second);
	}

	private static bool Matches(string action, string name)
	{
		return (object)action == (object)name || (action != null && action.Length == name.Length && string.Equals(action, name, StringComparison.OrdinalIgnoreCase));
	}
	private static bool Matches(string action, string a, string b) => Matches(action, a) || Matches(action, b);
	private static bool IsMenuAction(string action) => Matches(action, "UISubmit", "UICancel") || Matches(action, "UIAbort") || Matches(action, "UIShoulderLeft", "UIShoulderRight");
	// Method groups would allocate a new delegate at every use.
	private static readonly Func<KeyCode, bool> KeyHeld = Input.GetKey, KeyDown = Input.GetKeyDown, KeyUp = Input.GetKeyUp;
	private static readonly Func<string, float> AxisRaw = Input.GetAxisRaw;
}

#if UNITY_ANDROID && !UNITY_EDITOR
[DefaultExecutionOrder(-32000)]
internal sealed class AndroidNativeTriggerSampler : MonoBehaviour
{
	private EventSystem lastEventSystem;
	private StandaloneInputModule lastModule;
	[RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.BeforeSceneLoad)]
	private static void Install()
	{
		var go = new GameObject("Android native trigger input");
		DontDestroyOnLoad(go);
		go.AddComponent<AndroidNativeTriggerSampler>();
	}

	private void OnApplicationFocus(bool focused) { if (!focused) AndroidControllerActivators.Suspend(); }
	private void OnApplicationPause(bool paused) { if (paused) AndroidControllerActivators.Suspend(); }

	private void Update()
	{
		AndroidNativeInput.SampleTriggers();
		var events = EventSystem.current;
		if (events == null) { lastEventSystem = null; lastModule = null; return; }
		if (events == lastEventSystem && lastModule != null && lastModule.inputOverride != null) return;
		var module = events.GetComponent<StandaloneInputModule>();
		if (module == null) return;
		if (events != lastEventSystem || module.inputOverride == null)
		{
			var input = events.GetComponent<AndroidUiInputOverride>();
			if (input == null) input = events.gameObject.AddComponent<AndroidUiInputOverride>();
			module.inputOverride = input;
			lastEventSystem = events;
			lastModule = module;
		}
	}
}
#endif

// Android can report a controller Start press as both joystick button 10 and
// Return. Start is the pause action; do not also submit the focused UI button.
internal sealed class AndroidUiInputOverride : BaseInput
{
	public override float GetAxisRaw(string axisName) => AndroidNativeInput.UiAxis(axisName);

	public override bool GetButtonDown(string buttonName)
	{
		// StandaloneInputModule also queries axis names as buttons. A stale Unity
		// axis must not turn a neutral native vector into a phantom menu step;
		// its normal vector/direction repeat handling supplies navigation instead.
		if (AndroidDeviceInput.HasControllerAxes && (buttonName == "Horizontal"
			|| buttonName == "Vertical" || buttonName == "NativeChestHorizontal")) return false;
		if (string.Equals(buttonName, "Submit", StringComparison.OrdinalIgnoreCase) && Input.GetKeyDown(KeyCode.JoystickButton10)) return false;
		if (AndroidNativeInput.SwapMenuButtons)
		{
			if (string.Equals(buttonName, "Submit", StringComparison.OrdinalIgnoreCase)) return AndroidNativeInput.MenuButtonPressed(true, true, Input.GetKeyDown);
			if (string.Equals(buttonName, "Cancel", StringComparison.OrdinalIgnoreCase)) return AndroidNativeInput.MenuButtonPressed(false, true, Input.GetKeyDown);
		}
		return base.GetButtonDown(buttonName);
	}
}
