package com.nvidia.devtech;

import java.util.HashMap;

/**
 * Nilai yang diminta libGTASA lewat NvUtil (nv_util.cpp): getInstance, hasAppLocalValue, getAppLocalValue,
 * setAppLocalValue, getParameter. Kunci yang dipakai game: STORAGE_ROOT dan STORAGE_ROOT_BASE.
 */
public class NvUtil {
    private static final NvUtil instance = new NvUtil();
    private final HashMap<String, String> values = new HashMap<>();
    private final HashMap<String, String> parameters = new HashMap<>();

    public static NvUtil getInstance() {
        return instance;
    }

    public synchronized boolean hasAppLocalValue(String name) {
        return values.containsKey(name);
    }

    public synchronized String getAppLocalValue(String name) {
        return values.get(name);
    }

    public synchronized void setAppLocalValue(String name, String value) {
        values.put(name, value);
    }

    public synchronized String getParameter(String name) {
        return parameters.get(name);
    }

    public synchronized void setParameter(String name, String value) {
        parameters.put(name, value);
    }
}
