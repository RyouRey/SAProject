package com.wardrumstudios.utils;

/** Notifikasi lokal (ANDService.cpp). Objeknya diserahkan ke native lewat jniWarService(). */
public class WarService {
    public native void jniWarService();

    public void LocalPushNotification(int secondsToFire, String title, String message) {
    }

    public void LocalPushNotificationCancel() {
    }
}
