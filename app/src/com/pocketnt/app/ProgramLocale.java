package com.pocketnt.app;

import android.app.AlertDialog;
import android.content.Context;
import android.content.SharedPreferences;

import java.util.ArrayList;
import java.util.List;

/**
 * The locale programs run with, which need not be the language of the installed Windows: a Japanese game on English
 * Windows, as Locale Emulator does on a PC. The kernel is told at the start of a session and answers for it. The
 * language of the installed Windows is not offered, as that is the default already.
 */
final class ProgramLocale {
    /** The kernel's name for the locale of each Windows image, by the image's language. */
    private static String kernelName(String language) {
        switch (language) {
            case "en": return "en-US";
            case "zh": return "zh-CN";
            case "zh-Hant": return "zh-TW";
            case "cs": return "cs-CZ";
            case "de": return "de-DE";
            case "es": return "es-ES";
            case "fr": return "fr-FR";
            case "it": return "it-IT";
            case "nl": return "nl-NL";
            case "pl": return "pl-PL";
            case "pt": return "pt-BR";
            case "ro": return "ro-RO";
            case "tr": return "tr-TR";
            case "ru": return "ru-RU";
            case "uk": return "uk-UA";
            case "th": return "th-TH";
            case "ar": return "ar-SA";
            case "ja": return "ja-JP";
            case "ko": return "ko-KR";
            default: return null;
        }
    }

    private ProgramLocale() { }

    private static SharedPreferences prefs(Context ctx) {
        return ctx.getSharedPreferences("app", Context.MODE_PRIVATE);
    }

    /** For the kernel's POCKETNT_LOCALE; null where programs keep the language of the installed Windows. */
    static String setting(Context ctx) {
        String chosen = prefs(ctx).getString("program locale", "");
        // Windows installed again in the chosen language makes the choice the default; it no longer says anything.
        if (chosen.equals(kernelName(prefs(ctx).getString("windows language", "")))) return null;
        return chosen.isEmpty() ? null : chosen;
    }

    static void choose(MainActivity a) {
        String installed = prefs(a).getString("windows language", "");
        String chosen = setting(a);
        List<String> names = new ArrayList<>(), values = new ArrayList<>();
        names.add(a.getString(R.string.locale_windows, WindowsImage.of(installed).name));
        values.add("");
        for (WindowsImage image : WindowsImage.ALL) {
            if (image.language.equals(installed)) continue;  // the default above is this one
            names.add(image.name);
            values.add(kernelName(image.language));
        }
        int now = Math.max(0, values.indexOf(chosen == null ? "" : chosen));
        new AlertDialog.Builder(a).setTitle(R.string.locale_programs)
                .setSingleChoiceItems(names.toArray(new String[0]), now, (d, i) -> {
                    d.dismiss();
                    if (values.get(i).equals(chosen == null ? "" : chosen)) return;
                    prefs(a).edit().putString("program locale", values.get(i)).apply();
                    new AlertDialog.Builder(a).setMessage(R.string.locale_restart)
                            .setPositiveButton(R.string.drive_restart, (dialog, which) -> a.restart())
                            .setNegativeButton(R.string.cancel, null).show();
                })
                .setNegativeButton(R.string.cancel, null).show();
    }
}
