package org.cagnulen.qdomyoszwift

import android.app.AlertDialog
import android.os.Bundle
import android.os.SystemClock
import androidx.activity.ComponentActivity
import androidx.health.connect.client.PermissionController

class HealthConnectPermissionActivity : ComponentActivity() {
    private var askedAt = 0L

    private val permissionLauncher = registerForActivityResult(
        PermissionController.createRequestPermissionResultContract()
    ) { grantedPermissions ->
        QLog.d(TAG, "Health Connect permission request finished. Granted: $grantedPermissions")
        val asked = intent.getStringArrayListExtra(EXTRA_PERMISSIONS).orEmpty()
        val locked = MobeatzHealth.prompt.isLocked(
            grantedMore = asked.any { it in grantedPermissions },
            milliseconds = SystemClock.elapsedRealtime() - askedAt
        )
        if (askedAt > 0 && locked && intent.getBooleanExtra(EXTRA_BY_PERSON, false)) {
            MobeatzHealth.openSettings(this)
        }
        MobeatzHealth.refresh(applicationContext)
        finish()
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        // Exported aliases only show what happens to the data, even for explicit intents
        // with unexpected actions or extras. Permission requests remain internal.
        if (intent.component?.className != HealthConnectPermissionActivity::class.java.name) {
            AlertDialog.Builder(this)
                .setTitle("Mobeatz und Health Connect")
                .setMessage(
                    "Mobeatz schreibt deine beendeten Trainings in Health Connect: Dauer, Puls, Leistung, Tritte, " +
                        "Distanz, Geschwindigkeit, Pausen und Kalorien.\n\n" +
                        "Wenn du es erlaubst, liest Mobeatz dein Gewicht und deine Größe und berechnet damit deine " +
                        "Kalorien. Änderst du die beiden Werte in Mobeatz, stehen sie danach auch in Health Connect. " +
                        "Sonst liest Mobeatz dort nichts.\n\n" +
                        "Der Ton für die Beta-Funktion „Musiktakt“ hat damit nichts zu tun: Er bleibt im " +
                        "Arbeitsspeicher deines Handys. Mobeatz speichert und verschickt ihn nicht."
                )
                .setPositiveButton(android.R.string.ok, null)
                .setOnDismissListener { finish() }
                .show()
            return
        }

        MobeatzHealth.prompt.opened()
        if (savedInstanceState != null) {
            return // created again during the question, its answer still comes
        }
        try {
            permissionLauncher.launch(intent.getStringArrayListExtra(EXTRA_PERMISSIONS).orEmpty().toSet())
            askedAt = SystemClock.elapsedRealtime()
        } catch (t: Throwable) {
            QLog.w(TAG, "Health Connect permission launcher failed", t)
            finish()
        }
    }

    override fun onDestroy() {
        MobeatzHealth.prompt.closed()
        super.onDestroy()
    }

    companion object {
        const val EXTRA_PERMISSIONS = "org.cagnulen.qdomyoszwift.healthconnect.PERMISSIONS"
        const val EXTRA_BY_PERSON = "app.mobeatz.BY_PERSON"

        private const val TAG = "HealthConnectPermissionActivity"
    }
}
