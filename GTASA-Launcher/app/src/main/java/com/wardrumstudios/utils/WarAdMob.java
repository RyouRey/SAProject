package com.wardrumstudios.utils;

/** Iklan (ANDService.cpp): tidak dipakai. Objeknya diserahkan ke native lewat jniWarAdMob(). */
public class WarAdMob {
    public native void jniWarAdMob();

    public void ShowAdPopup() {
    }

    public int GetAdState(int adResultType) {
        return 0;
    }
}
