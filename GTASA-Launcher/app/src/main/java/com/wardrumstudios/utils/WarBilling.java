package com.wardrumstudios.utils;

/** Pembelian dalam aplikasi (war_billing.cpp): tidak dipakai, semua menolak. */
public class WarBilling extends WarGamepad {
    // didaftarkan native di WarBillingInit (RegisterNatives)
    public native void notifyChange(String sku, int eventId);
    public native void changeConnection(boolean connected);

    public void AddSKU(String sku) {
    }

    public boolean InitBilling() {
        return false;
    }

    public boolean RequestPurchase(String sku) {
        return false;
    }

    public String LocalizedPrice(String sku) {
        return "";
    }

    public void SetBillingKey(String key) {
    }
}
