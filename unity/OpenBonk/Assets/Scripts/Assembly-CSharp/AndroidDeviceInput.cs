using UnityEngine;
using Assets.Scripts.Utility;
using Assets.Scripts.Actors.Player;
using Assets.Scripts.Managers;

// Android's device axes avoid Unity's device-specific legacy joystick mapping.
internal static class AndroidDeviceInput
{
    internal static Vector2 Move { get; private set; }
    internal static Vector2 Look { get; private set; }
    internal static bool HasControllerAxes { get; private set; }
    internal static bool HasControllerLook { get; private set; }
    internal static Vector2 MouseDelta { get; private set; }
    internal static bool MouseCaptured { get; private set; }
    internal static bool MouseAim { get; private set; }
    internal static int ControllerButtons { get; private set; }
    internal static int ControllerRevision { get; private set; }
#if OPENBONK_SWITCH
    [System.Runtime.InteropServices.DllImport("libc")]
    private static extern void bonk_snapshot(float[] axes, out int buttons);
    [System.Runtime.InteropServices.DllImport("libc")]
    private static extern void bonk_set_playing(int on);
    private static readonly float[] switchAxes = new float[12];
#elif UNITY_ANDROID && !UNITY_EDITOR
    private static AndroidJavaObject activity;
    private static bool unavailable;
#endif

    internal static Vector2 CombineMovement(Vector2 stick, Vector2 dpad)
    {
        stick = AndroidNativeInput.ApplyMoveStickDeadZone(stick);
        return new Vector2(AndroidNativeInput.CombineMoveAxis(stick.x, dpad.x),
            AndroidNativeInput.CombineMoveAxis(stick.y, dpad.y));
    }

    internal static Vector2 FilterLook(Vector2 raw)
    {
        // Match the existing controller-look axes: down is positive, 0.2 dead zone.
        return new Vector2(Mathf.Abs(raw.x) <= .2f ? 0f : Mathf.Clamp(raw.x, -1f, 1f),
            Mathf.Abs(raw.y) <= .2f ? 0f : Mathf.Clamp(raw.y, -1f, 1f));
    }

    internal static bool WantsPointerCapture()
    {
        return Application.isFocused && !MyTime.paused && MyTime.unpauseTick < MyTime.tick
            && GameManager.Instance != null && GameManager.Instance.IsPlaying() && !GameManager.Instance.cutscene
            && MyPlayer.Instance != null && MyPlayer.Instance.hasStarted && !MyPlayer.Instance.IsDead()
            && UiManager.Instance != null && UiManager.Instance.encounterWindows != null
            && !UiManager.Instance.encounterWindows.HasEncounter()
            && PlayerCamera.Instance != null && PlayerCamera.Instance.GetCameraState() == PlayerCamera.ECameraState.Player3rd
            && !PlayerInput.IsConsoleOpen();
    }

    internal static void Sample()
    {
        Move = Look = MouseDelta = Vector2.zero;
        HasControllerAxes = HasControllerLook = false;
        ControllerButtons = 0;
        MouseCaptured = MouseAim = false;
#if OPENBONK_SWITCH
        bool capture = WantsPointerCapture();
        bonk_set_playing(capture ? 1 : 0);
        bonk_snapshot(switchAxes, out int held);
        ControllerButtons = held;
        if (!Application.isFocused) return;
        Move = CombineMovement(new Vector2(switchAxes[0], switchAxes[1]), new Vector2(switchAxes[2], switchAxes[3]));
        Look = FilterLook(new Vector2(switchAxes[8], switchAxes[9]));
        HasControllerAxes = switchAxes[10] != 0f;
        HasControllerLook = switchAxes[11] != 0f;
        MouseCaptured = capture && switchAxes[6] != 0f;
        MouseAim = MouseCaptured && switchAxes[7] != 0f;
#elif UNITY_ANDROID && !UNITY_EDITOR
        if (unavailable) return;
        try
        {
            if (activity == null)
                using (var player = new AndroidJavaClass("com.unity3d.player.UnityPlayer"))
                    activity = player.GetStatic<AndroidJavaObject>("currentActivity");
            bool capture = WantsPointerCapture();
            activity.Call("setOpenBonkPointerCapture", capture);
            float[] state = activity.Call<float[]>("pollOpenBonkInput");
            ControllerRevision = activity.Call<int>("getOpenBonkControllerRevision");
            ControllerButtons = activity.Call<int>("getOpenBonkControllerButtons");
            if (state == null || state.Length != 12 || !Application.isFocused) return;
            Move = CombineMovement(new Vector2(state[0], state[1]), new Vector2(state[2], state[3]));
            Look = FilterLook(new Vector2(state[8], state[9]));
            HasControllerAxes = state[10] != 0;
            HasControllerLook = state[11] != 0;
            MouseCaptured = capture && state[6] != 0;
            if (MouseCaptured)
            {
                // Match legacy Mouse X/Y's default 0.1 sensitivity; Android Y points down.
                MouseDelta = new Vector2(state[4], -state[5]) * .1f;
                MouseAim = state[7] != 0;
            }
        }
        catch (AndroidJavaException error)
        {
            unavailable = true;
            Debug.LogWarning("Android device input unavailable; using Unity input: " + error.Message);
        }
#endif
    }
}
