package org.oguzdows.mobile;

import android.Manifest;
import android.app.NotificationManager;
import android.app.role.RoleManager;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.pm.PackageManager;
import android.media.AudioManager;
import android.os.BatteryManager;
import android.os.Build;
import android.telephony.SubscriptionManager;

import org.json.JSONObject;

/** Only platform-derived state. No synthetic connected/sent/installed values. */
public final class PlatformState {
    public static final String CHANGED = "org.oguzdows.mobile.STATE_CHANGED";
    private PlatformState() {}

    public static boolean granted(Context context, String permission) {
        return context.checkSelfPermission(permission) == PackageManager.PERMISSION_GRANTED;
    }

    public static boolean roleAvailable(Context context, String role) {
        if (Build.VERSION.SDK_INT >= 29) {
            RoleManager roles = context.getSystemService(RoleManager.class);
            return roles != null && roles.isRoleAvailable(role);
        }
        return RoleManager.ROLE_HOME.equals(role)
            || RoleManager.ROLE_DIALER.equals(role)
            || RoleManager.ROLE_SMS.equals(role);
    }

    public static boolean role(Context context, String role) {
        if (Build.VERSION.SDK_INT >= 29) {
            RoleManager roles = context.getSystemService(RoleManager.class);
            return roles != null && roles.isRoleAvailable(role) && roles.isRoleHeld(role);
        }
        if (RoleManager.ROLE_DIALER.equals(role)) {
            android.telecom.TelecomManager telecom = context.getSystemService(android.telecom.TelecomManager.class);
            return telecom != null && context.getPackageName().equals(telecom.getDefaultDialerPackage());
        }
        if (RoleManager.ROLE_SMS.equals(role)) {
            return context.getPackageName().equals(android.provider.Telephony.Sms.getDefaultSmsPackage(context));
        }
        if (RoleManager.ROLE_HOME.equals(role)) {
            Intent home = new Intent(Intent.ACTION_MAIN).addCategory(Intent.CATEGORY_HOME);
            android.content.pm.ResolveInfo ri = context.getPackageManager().resolveActivity(home, PackageManager.MATCH_DEFAULT_ONLY);
            return ri != null && ri.activityInfo != null && context.getPackageName().equals(ri.activityInfo.packageName);
        }
        return false;
    }

    public static Intent requestRoleIntent(Context context, String role) {
        if (Build.VERSION.SDK_INT >= 29) {
            RoleManager roles = context.getSystemService(RoleManager.class);
            return roles != null ? roles.createRequestRoleIntent(role) : null;
        }
        if (RoleManager.ROLE_DIALER.equals(role)) {
            return new Intent(android.telecom.TelecomManager.ACTION_CHANGE_DEFAULT_DIALER)
                .putExtra(android.telecom.TelecomManager.EXTRA_CHANGE_DEFAULT_DIALER_PACKAGE_NAME, context.getPackageName());
        }
        if (RoleManager.ROLE_SMS.equals(role)) {
            return new Intent(android.provider.Telephony.Sms.Intents.ACTION_CHANGE_DEFAULT)
                .putExtra(android.provider.Telephony.Sms.Intents.EXTRA_PACKAGE_NAME, context.getPackageName());
        }
        return new Intent(android.provider.Settings.ACTION_MANAGE_DEFAULT_APPS_SETTINGS);
    }

    public static void changed(Context context) {
        context.sendBroadcast(new Intent(CHANGED).setPackage(context.getPackageName()));
    }

    public static JSONObject snapshot(Context context) throws Exception {
        PackageManager pm = context.getPackageManager();
        JSONObject state = new JSONObject();
        state.put("platform", "android");
        state.put("version", BuildConfig.VERSION_NAME);
        state.put("sdk", Build.VERSION.SDK_INT);
        state.put("contactsPermission", granted(context, Manifest.permission.READ_CONTACTS));
        state.put("themeAccent", ShellStyles.webAccent(new LauncherStore(context).wallpaper()));
        state.put("themeColor", String.format(java.util.Locale.ROOT, "#%06X",
            ShellStyles.accent(new LauncherStore(context).wallpaper(), NativeUi.dark(context)) & 0x00FFFFFF));
        state.put("callingAvailable", pm.hasSystemFeature(PackageManager.FEATURE_TELEPHONY));
        state.put("smsAvailable", pm.hasSystemFeature(PackageManager.FEATURE_TELEPHONY));
        state.put("dialerRoleAvailable", roleAvailable(context, RoleManager.ROLE_DIALER));
        state.put("smsRoleAvailable", roleAvailable(context, RoleManager.ROLE_SMS));
        state.put("dialerRole", role(context, RoleManager.ROLE_DIALER));
        state.put("smsRole", role(context, RoleManager.ROLE_SMS));
        state.put("phonePermission", granted(context, Manifest.permission.CALL_PHONE));
        state.put("smsPermission", granted(context, Manifest.permission.SEND_SMS)
            && granted(context, Manifest.permission.RECEIVE_SMS) && granted(context, Manifest.permission.READ_SMS));
        state.put("notificationPermission", Build.VERSION.SDK_INT < 33 || granted(context, Manifest.permission.POST_NOTIFICATIONS));
        state.put("smsSubscription", SubscriptionManager.getDefaultSmsSubscriptionId());
        JSONObject call = CallController.snapshot();
        state.put("call", call == null ? JSONObject.NULL : call);
        state.put("mmsNotices", SmsJournal.get(context).mmsCount());
        Intent battery = context.registerReceiver(null, new IntentFilter(Intent.ACTION_BATTERY_CHANGED));
        int level = battery == null ? -1 : battery.getIntExtra(BatteryManager.EXTRA_LEVEL, -1);
        int scale = battery == null ? -1 : battery.getIntExtra(BatteryManager.EXTRA_SCALE, -1);
        state.put("battery", level < 0 || scale < 1 ? JSONObject.NULL : level * 100 / scale);
        AudioManager audio = context.getSystemService(AudioManager.class);
        int max = audio == null ? 0 : audio.getStreamMaxVolume(AudioManager.STREAM_MUSIC);
        state.put("mediaVolume", max < 1 ? JSONObject.NULL : Math.round(100f * audio.getStreamVolume(AudioManager.STREAM_MUSIC) / max));
        state.put("modelConnected", false);
        state.put("mmsSupported", false);
        state.put("rcsSupported", false);
        state.put("gmsBundled", false);
        NotificationManager notifications = context.getSystemService(NotificationManager.class);
        state.put("notificationsEnabled", notifications != null && notifications.areNotificationsEnabled());
        return state;
    }
}
