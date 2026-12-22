package org.cagnulen.qdomyoszwift

import android.app.Activity
import android.content.Context
import android.content.Intent
import android.net.Uri
import android.os.Build
import android.provider.Settings
import androidx.health.connect.client.HealthConnectClient
import androidx.health.connect.client.records.Record
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import org.json.JSONObject

/** Between src/mobeatz/healthconnect.cpp and Health Connect. All calls return at once, the answers come natively. */
object MobeatzHealth {
    private const val TAG = "MobeatzHealth"
    private const val PROVIDER = "com.google.android.apps.healthdata"

    @JvmField
    val prompt = PermissionPrompt()
    private val oneAtATime = Mutex()

    /** state: ready, missing (then the names of what is missing, with commas), update or unavailable. */
    @JvmStatic
    private external fun nativeStatus(state: String, missing: String)

    @JvmStatic
    private external fun nativeResult(id: String, state: String, message: String)

    @JvmStatic
    fun refresh(context: Context) = inBackground {
        var missing = ""
        val state = try {
            when (sdkStatus(context)) {
                HealthConnectClient.SDK_AVAILABLE -> {
                    missing = HealthTransfer.missing(client(context).permissionController.getGrantedPermissions())
                        .joinToString(",")
                    if (missing.isEmpty()) "ready" else "missing"
                }
                HealthConnectClient.SDK_UNAVAILABLE_PROVIDER_UPDATE_REQUIRED -> "update"
                else -> "unavailable"
            }
        } catch (t: Throwable) {
            QLog.w(TAG, "status not readable", t)
            "unavailable"
        }
        QLog.d(TAG, "status $state, missing: $missing")
        toApp { nativeStatus(state, missing) }
    }

    /** training: JSON, see HealthConnect::toJson(). */
    @JvmStatic
    fun send(context: Context, id: String, training: String) = inBackground {
        val result = oneAtATime.withLock {
            try {
                when (sdkStatus(context)) {
                    HealthConnectClient.SDK_AVAILABLE ->
                        HealthTransfer.send(JSONObject(training), Client(client(context))) { what, t -> QLog.w(TAG, what, t) }
                    HealthConnectClient.SDK_UNAVAILABLE_PROVIDER_UPDATE_REQUIRED ->
                        HealthTransfer.Result("failed", "Health Connect muss installiert oder aktualisiert werden.")
                    else -> HealthTransfer.Result("failed", "Dieses Gerät hat kein Health Connect.")
                }
            } catch (t: Throwable) {
                QLog.w(TAG, "transfer failed", t)
                HealthTransfer.Result("failed", "Das Training ließ sich nicht übertragen.")
            }
        }
        QLog.d(TAG, "transfer of $id: ${result.state} ${result.message}")
        toApp { nativeResult(id, result.state, result.message) }
    }

    /** byPerson: a button was pressed. If Android has locked the question, the settings open instead. */
    @JvmStatic
    fun requestPermissions(activity: Activity, byPerson: Boolean) = inBackground {
        try {
            if (!prompt.mayAsk() || sdkStatus(activity) != HealthConnectClient.SDK_AVAILABLE) {
                return@inBackground
            }
            val missing = HealthTransfer.permissions() - client(activity).permissionController.getGrantedPermissions()
            if (missing.isEmpty()) {
                refresh(activity)
                return@inBackground
            }
            val intent = Intent(activity, HealthConnectPermissionActivity::class.java)
                .putStringArrayListExtra(HealthConnectPermissionActivity.EXTRA_PERMISSIONS, ArrayList(missing))
                .putExtra(HealthConnectPermissionActivity.EXTRA_BY_PERSON, byPerson)
            activity.runOnUiThread {
                try {
                    activity.startActivity(intent)
                } catch (t: Throwable) {
                    QLog.w(TAG, "question for permissions failed", t)
                }
            }
        } catch (t: Throwable) {
            QLog.w(TAG, "question for permissions failed", t)
        }
    }

    /** The page where the permissions of this app can be switched, or the closest one that opens. */
    @JvmStatic
    fun openSettings(activity: Activity) {
        val app = Uri.fromParts("package", activity.packageName, null)
        // MANAGE_HEALTH_PERMISSIONS is only for the system (it needs GRANT_RUNTIME_PERMISSIONS)
        val pages = listOf(
            Intent("android.health.connect.action.SHOW_HEALTH_PERMISSIONS")
                .putExtra(Intent.EXTRA_PACKAGE_NAME, activity.packageName),
            Intent("android.health.connect.action.HEALTH_HOME_SETTINGS"), // from Android 14
            Intent("androidx.health.ACTION_HEALTH_CONNECT_SETTINGS"),     // the app on Android 13 and older
            Intent(Intent.ACTION_VIEW, Uri.parse("market://details?id=$PROVIDER")),
            Intent(Settings.ACTION_APPLICATION_DETAILS_SETTINGS, app)
        )
        activity.runOnUiThread {
            for (page in pages) {
                try {
                    activity.startActivity(page)
                    QLog.d(TAG, "opened ${page.action}")
                    return@runOnUiThread
                } catch (t: Throwable) {
                    QLog.d(TAG, "cannot open ${page.action}: ${t.message}")
                }
            }
        }
    }

    private fun sdkStatus(context: Context) =
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.O) HealthConnectClient.SDK_UNAVAILABLE
        else HealthConnectClient.getSdkStatus(context.applicationContext, PROVIDER)

    private fun client(context: Context) = HealthConnectClient.getOrCreate(context.applicationContext, PROVIDER)

    // Android can bring the question for permissions back in a new process, without Qt
    private fun toApp(call: () -> Unit) = try {
        call()
    } catch (e: UnsatisfiedLinkError) {
        QLog.w(TAG, "the app is not loaded", e)
    }

    private fun inBackground(work: suspend () -> Unit) {
        CoroutineScope(Dispatchers.IO).launch { work() }
    }

    private class Client(private val client: HealthConnectClient) : HealthRecords {
        override suspend fun grantedPermissions() = client.permissionController.getGrantedPermissions()
        override suspend fun insert(records: List<Record>) {
            client.insertRecords(records)
        }
    }
}
