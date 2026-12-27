package org.cagnulen.qdomyoszwift

import android.os.RemoteException
import androidx.health.connect.client.permission.HealthPermission
import androidx.health.connect.client.records.ActiveCaloriesBurnedRecord
import androidx.health.connect.client.records.CyclingPedalingCadenceRecord
import androidx.health.connect.client.records.DistanceRecord
import androidx.health.connect.client.records.ExerciseSegment
import androidx.health.connect.client.records.ExerciseSessionRecord
import androidx.health.connect.client.records.HeartRateRecord
import androidx.health.connect.client.records.PowerRecord
import androidx.health.connect.client.records.Record
import androidx.health.connect.client.records.SpeedRecord
import androidx.health.connect.client.records.TotalCaloriesBurnedRecord
import androidx.health.connect.client.records.metadata.Metadata
import androidx.health.connect.client.units.Energy
import androidx.health.connect.client.units.Length
import androidx.health.connect.client.units.Power
import androidx.health.connect.client.units.Velocity
import kotlinx.coroutines.TimeoutCancellationException
import kotlinx.coroutines.withTimeout
import org.json.JSONArray
import org.json.JSONObject
import java.io.IOException
import java.time.Instant
import java.time.ZoneId
import kotlin.reflect.KClass

/** Health Connect as far as a transfer needs it, in tests a list of records. */
interface HealthRecords {
    suspend fun grantedPermissions(): Set<String>

    /** All of them or none. */
    suspend fun insert(records: List<Record>)
}

/** Brings one stored training of Mobeatz (TrainingStore, as JSON) to Health Connect. */
object HealthTransfer {
    /** state: "sent" or "failed", stored with the training. message: for the person, empty if all is well. */
    data class Result(val state: String, val message: String)

    /** id: part of the ids in Health Connect, never change it. */
    private class Kind(val id: String, val name: String, val type: KClass<out Record>)

    // The session comes first: without it there would be loose values that belong to no training.
    // No heart rate variability: under load it says nothing, and lost beats give values Health Connect refuses
    private val kinds = listOf(
        Kind("session", "Trainings", ExerciseSessionRecord::class),
        Kind("heart", "Puls", HeartRateRecord::class),
        Kind("power", "Leistung", PowerRecord::class),
        Kind("cadence", "Tritte", CyclingPedalingCadenceRecord::class), // has the permission of the trainings
        Kind("distance", "Distanz", DistanceRecord::class),
        Kind("speed", "Geschwindigkeit", SpeedRecord::class),
        Kind("calories", "Kalorien", TotalCaloriesBurnedRecord::class),
        // Other apps show either these or the total ones with a training
        Kind("active-calories", "Aktive Kalorien", ActiveCaloriesBurnedRecord::class)
    )

    private const val TIMEOUT_MS = 30_000L

    @JvmStatic
    fun permissions(): Set<String> = kinds.map { permission(it) }.toSet()

    /** Names of the kinds of data that lack their permission, in German. */
    fun missing(granted: Set<String>): List<String> =
        kinds.distinctBy { permission(it) }.filter { permission(it) !in granted }.map { it.name }

    /** log: gets the technical side of what went wrong. */
    suspend fun send(
        training: JSONObject,
        target: HealthRecords,
        log: (String, Throwable) -> Unit = { _, _ -> }
    ): Result {
        if (training.optBoolean("simulated")) {
            return Result("failed", "Simulierte Trainings werden nicht übertragen.")
        }
        val granted = try {
            withTimeout(TIMEOUT_MS) { target.grantedPermissions() }
        } catch (e: Exception) {
            log("permissions not readable", e)
            return Result("failed", reason(e) + ".")
        }

        val lost = mutableListOf<String>()
        for (kind in kinds) {
            var invalid = 0
            suspend fun write(withPauses: Boolean) {
                record(kind, training, withPauses) { invalid++ }?.let { withTimeout(TIMEOUT_MS) { target.insert(listOf(it)) } }
            }
            val problem = if (permission(kind) !in granted) {
                "keine Berechtigung"
            } else {
                try {
                    // One call for each kind: a refused one does not take the others with it
                    try {
                        write(withPauses = true)
                    } catch (e: IllegalArgumentException) {
                        if (kind.type != ExerciseSessionRecord::class) throw e
                        log("${kind.name} not written, trying without the pauses", e)
                        write(withPauses = false)
                        lost += "Pausen (${reason(e)})"
                    }
                    null
                } catch (e: Exception) {
                    log("${kind.name} not written", e)
                    reason(e)
                }
            }
            if (problem == null) {
                if (invalid > 0) {
                    lost += "${kind.name} (" + (if (invalid == 1) "1 ungültiger Wert" else "$invalid ungültige Werte") + ")"
                }
                continue
            }
            if (kind.type == ExerciseSessionRecord::class) {
                return Result(
                    "failed",
                    if (permission(kind) !in granted) "Die Berechtigung, Trainings zu schreiben, fehlt." else "$problem."
                )
            }
            lost += "${kind.name} ($problem)"
        }
        return Result("sent", if (lost.isEmpty()) "" else lost.joinToString(prefix = "Es fehlt: ", postfix = "."))
    }

    private fun permission(kind: Kind) = HealthPermission.getWritePermission(kind.type)

    private fun reason(e: Exception) = when (e) {
        is SecurityException -> "keine Berechtigung"
        is IllegalArgumentException -> "Health Connect lehnt die Werte ab"
        is TimeoutCancellationException, is IOException, is RemoteException -> "Health Connect antwortet nicht"
        else -> "Health Connect meldet einen Fehler"
    }

    /**
     * Null if the training has nothing of this kind. onInvalid: called for each value that is left out as impossible.
     * withPauses: note them in the session, the times count them anyway.
     */
    private fun record(kind: Kind, training: JSONObject, withPauses: Boolean, onInvalid: () -> Unit): Record? {
        val start = Instant.ofEpochSecond(training.getLong("start"))
        // The values have the seconds of the training, the pauses before them are missing in between: second and
        // duration in turn. A pause at second s came after the value of that second. Several can have the same second,
        // they are one here: Health Connect refuses a session whose segments overlap
        val noted = training.optJSONArray("pauses") ?: JSONArray()
        val pauses = (0 until noted.length() - 1 step 2).groupBy({ noted.getInt(it) }, { noted.getLong(it + 1) })
            .mapValues { it.value.sum() }
        fun time(second: Int) = start.plusSeconds(second + pauses.filterKeys { it < second }.values.sum())
        // The last value is measured at the end, a second later would be in the future
        val end = time(maxOf(1, training.getJSONArray("power").length() - 1))
        val zone = ZoneId.systemDefault().rules
        val startOffset = zone.getOffset(start)
        val endOffset = zone.getOffset(end)
        // The same id for every transfer of this training: Health Connect replaces the record, as the version grows
        val metadata = Metadata(
            clientRecordId = "mobeatz-${training.getString("id")}-${kind.id}",
            clientRecordVersion = System.currentTimeMillis(),
            recordingMethod = Metadata.RECORDING_METHOD_ACTIVELY_RECORDED
        )

        // Only the person says "laufband". What the driver of QZ says does not count, a crosstrainer can run as treadmill
        val (exercise, equipment) = when (training.optString("device")) {
            "laufband" -> ExerciseSessionRecord.EXERCISE_TYPE_RUNNING_TREADMILL to "Laufband"
            "cycling" -> ExerciseSessionRecord.EXERCISE_TYPE_BIKING_STATIONARY to "Cycling"
            else -> ExerciseSessionRecord.EXERCISE_TYPE_ELLIPTICAL to "Crosstrainer"
        }

        // One value per second. Outside of the range the record throws, the value is an error of the sensor
        fun <T> samples(name: String, range: ClosedFloatingPointRange<Double>, sample: (Instant, Double) -> T): List<T> {
            val values = training.optJSONArray(name) ?: return emptyList()
            return (0 until values.length()).mapNotNull { i ->
                val value = values.optDouble(i, Double.NaN)
                if (value in range) return@mapNotNull sample(time(i), value)
                // Missing ones are no error, and a pulse of 0 is none
                if (!value.isNaN() && !(name == "heart" && value == 0.0)) onInvalid()
                null
            }
        }

        return when (kind.type) {
            ExerciseSessionRecord::class -> ExerciseSessionRecord(
                startTime = start, startZoneOffset = startOffset, endTime = end, endZoneOffset = endOffset,
                exerciseType = exercise,
                title = training.optString("title").ifBlank { equipment },
                metadata = metadata,
                segments = if (!withPauses) emptyList() else pauses.mapNotNull { (second, duration) ->
                    val from = time(second)
                    val to = minOf(from.plusSeconds(duration), end) // the last one can go on after the end
                    if (from < to) ExerciseSegment(from, to, ExerciseSegment.EXERCISE_SEGMENT_TYPE_PAUSE) else null
                }
            )
            HeartRateRecord::class -> samples("heart", 1.0..300.0) { time, value ->
                HeartRateRecord.Sample(time, Math.round(value))
            }.ifEmpty { null }?.let { HeartRateRecord(start, startOffset, end, endOffset, it, metadata) }
            PowerRecord::class -> samples("power", 0.0..100_000.0) { time, value ->
                PowerRecord.Sample(time, Power.watts(value))
            }.ifEmpty { null }?.let { PowerRecord(start, startOffset, end, endOffset, it, metadata) }
            CyclingPedalingCadenceRecord::class -> samples("cadence", 0.0..10_000.0) { time, value ->
                CyclingPedalingCadenceRecord.Sample(time, value)
            }.ifEmpty { null }?.let { CyclingPedalingCadenceRecord(start, startOffset, end, endOffset, it, metadata) }
            DistanceRecord::class -> training.optDouble("distance").takeIf { it > 0 }
                ?.let { DistanceRecord(start, startOffset, end, endOffset, Length.kilometers(it), metadata) }
            SpeedRecord::class -> samples("speed", 0.0..200.0) { time, value ->
                SpeedRecord.Sample(time, Velocity.kilometersPerHour(value))
            }.ifEmpty { null }?.let { SpeedRecord(start, startOffset, end, endOffset, it, metadata) }
            ActiveCaloriesBurnedRecord::class -> training.optDouble("activeCalories").takeIf { it > 0 }
                ?.let { ActiveCaloriesBurnedRecord(start, startOffset, end, endOffset, Energy.kilocalories(it), metadata) }
            else -> training.optDouble("calories").takeIf { it > 0 }
                ?.let { TotalCaloriesBurnedRecord(start, startOffset, end, endOffset, Energy.kilocalories(it), metadata) }
        }
    }
}

/**
 * Whether the question for permissions is on the screen. Never stored: QZ did, and when the app ended during the
 * question it never asked again. Follows the life of HealthConnectPermissionActivity, not its result, which can be lost.
 */
class PermissionPrompt {
    @Volatile
    private var open = false

    fun mayAsk() = !open
    fun opened() { open = true }
    fun closed() { open = false }

    /** After two refusals Android ends the question at once without showing it. */
    fun isLocked(grantedMore: Boolean, milliseconds: Long) = !grantedMore && milliseconds < 2000
}
