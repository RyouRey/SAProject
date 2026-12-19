package com.wardrumstudios.utils;

/** HTTP (war_http.cpp): tidak dipakai. Selalu mengembalikan string kosong, bukan null (native membaca hasilnya). */
public class WarHttp {
    private final WarBase base;

    public WarHttp(WarBase base) {
        this.base = base;
    }

    public String HttpGet(String url) {
        return "";
    }

    public String HttpPost(String url) {
        return "";
    }

    public byte[] HttpGetData(String url) {
        return new byte[0];
    }

    public void AddHttpGetLineFeeds(boolean add) {
    }
}
