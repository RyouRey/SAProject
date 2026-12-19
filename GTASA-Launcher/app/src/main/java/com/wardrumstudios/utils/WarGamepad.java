package com.wardrumstudios.utils;

import android.view.ViewParent;

/**
 * Gamepad (war_gamepad.cpp): GetGamepadType(I)I (-1 = tidak ada, pad sesudahnya tidak dibaca),
 * GetGamepadButtons(I)I, GetGamepadAxis(II)F, GetGamepadTrack(III)I. Untuk sekarang tanpa gamepad.
 */
public class WarGamepad extends WarBase {
    // didaftarkan native di WarGamepadInit (RegisterNatives)
    public native boolean processTouchpadAsPointer(ViewParent viewRoot, boolean processTouchpad);

    public int GetGamepadType(int padId) {
        return -1;
    }

    public int GetGamepadButtons(int padId) {
        return 0;
    }

    public float GetGamepadAxis(int padId, int axisId) {
        return 0f;
    }

    public int GetGamepadTrack(int padId, int trackId, int coord) {
        return 0;
    }
}
