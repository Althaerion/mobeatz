package org.cagnulen.qdomyoszwift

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
import kotlinx.coroutines.runBlocking
import org.json.JSONArray
import org.json.JSONObject
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.IOException
import java.time.Instant
import kotlin.reflect.KClass

/** A finished training goes in, the entries in Health Connect come out. */
class HealthTransferTest {

    /** Keeps what Health Connect would: a record with a known id replaces the one before if its version is not older. */
    private class Store(
        private val granted: Set<String> = HealthTransfer.permissions(),
        private val refuses: Map<KClass<out Record>, Exception> = emptyMap()
    ) : HealthRecords {
        val records = LinkedHashMap<String, Record>()

        override suspend fun grantedPermissions() = granted
        override suspend fun insert(records: List<Record>) {
            // All or nothing, as the real one
            records.forEach { record ->
                refuses[record::class]?.let { throw it }
                if (HealthPermission.getWritePermission(record::class) !in granted) throw SecurityException("not granted")
            }
            records.forEach { record ->
                val id = record.metadata.clientRecordId ?: "without id ${this.records.size}"
                val known = this.records[id]
                if (known == null || record.metadata.clientRecordVersion >= known.metadata.clientRecordVersion) {
                    this.records[id] = record
                }
            }
        }

        inline fun <reified T : Record> only(): T = records.values.filterIsInstance<T>().single()
        inline fun <reified T : Record> has(): Boolean = records.values.any { it is T }
    }

    private val start = Instant.parse("2026-12-06T15:43:36Z")

    private fun training(
        id: String = "20261206T154336Z",
        title: String = "",
        simulated: Boolean = false,
        power: List<Number?> = List(60) { 150 },
        heart: List<Number?> = List(60) { 140 },
        cadence: List<Number?> = List(60) { 72 },
        distance: Double = 0.5,
        calories: Double = 12.0
    ) = JSONObject().apply {
        put("id", id)
        put("title", title)
        put("simulated", simulated)
        put("start", start.epochSecond)
        put("power", JSONArray(power.map { it ?: JSONObject.NULL }))
        put("heart", JSONArray(heart.map { it ?: JSONObject.NULL }))
        put("cadence", JSONArray(cadence.map { it ?: JSONObject.NULL }))
        put("distance", distance)
        put("speed", JSONArray(cadence.map { if (it == null) JSONObject.NULL else 9 }))
        put("calories", calories)
        put("activeCalories", calories * 0.75)
    }

    private fun send(training: JSONObject, store: HealthRecords) = runBlocking { HealthTransfer.send(training, store) }
    private fun without(type: KClass<out Record>) = HealthTransfer.permissions() - HealthPermission.getWritePermission(type)

    @Test
    fun `a training arrives as elliptical session with its values`() {
        val store = Store()
        assertEquals(HealthTransfer.Result("sent", ""), send(training(title = "Abendrunde"), store))

        val session = store.only<ExerciseSessionRecord>()
        assertEquals(ExerciseSessionRecord.EXERCISE_TYPE_ELLIPTICAL, session.exerciseType)
        assertEquals("Abendrunde", session.title)
        assertEquals(start, session.startTime)
        assertEquals(start.plusSeconds(59), session.endTime)
        assertEquals(60, store.only<HeartRateRecord>().samples.size)
        assertEquals(140L, store.only<HeartRateRecord>().samples.last().beatsPerMinute)
        assertEquals(start.plusSeconds(59), store.only<HeartRateRecord>().samples.last().time)
        assertEquals(150.0, store.only<PowerRecord>().samples.first().power.inWatts, 0.001)
        assertEquals(72.0, store.only<CyclingPedalingCadenceRecord>().samples.first().revolutionsPerMinute, 0.001)
        assertEquals(0.5, store.only<DistanceRecord>().distance.inKilometers, 0.001)
        assertEquals(9.0, store.only<SpeedRecord>().samples.first().speed.inKilometersPerHour, 0.001)
        assertEquals(12.0, store.only<TotalCaloriesBurnedRecord>().energy.inKilocalories, 0.001)
        assertEquals(9.0, store.only<ActiveCaloriesBurnedRecord>().energy.inKilocalories, 0.001)
    }

    @Test
    fun `the time goes on in a pause`() {
        val store = Store()
        // 45 s after second 10, 300 s after second 30, and one after the last value
        val paused = training(heart = List(60) { it + 100 }).put("pauses", JSONArray(listOf(10, 45, 30, 300, 59, 20)))
        assertEquals("sent", send(paused, store).state)
        val times = store.only<HeartRateRecord>().samples.associate { it.beatsPerMinute.toInt() - 100 to it.time }
        assertEquals(start.plusSeconds(10), times[10])
        assertEquals(start.plusSeconds(11 + 45), times[11])
        assertEquals(start.plusSeconds(30 + 45), times[30])
        assertEquals(start.plusSeconds(31 + 345), times[31])
        assertEquals(start.plusSeconds(59 + 345), store.only<ExerciseSessionRecord>().endTime)
        // The pause after the last value is not part of the training
        assertEquals(
            listOf(start.plusSeconds(10) to start.plusSeconds(55), start.plusSeconds(75) to start.plusSeconds(375)),
            store.only<ExerciseSessionRecord>().segments.map { it.startTime to it.endTime }
        )
        assertTrue(store.only<ExerciseSessionRecord>().segments.all { it.segmentType == ExerciseSegment.EXERCISE_SEGMENT_TYPE_PAUSE })
    }

    // Paused again before the next value: Health Connect refuses segments that overlap, and the whole training with them
    @Test
    fun `several pauses in the same second are one`() {
        val store = Store()
        val long = training(power = List(4500) { 150 }, heart = List(4500) { 140 }, cadence = List(4500) { 72 })
            .put("pauses", JSONArray(listOf(100, 20, 1500, 4, 1500, 26, 1500, 1)))
        assertEquals(HealthTransfer.Result("sent", ""), send(long, store))
        val session = store.only<ExerciseSessionRecord>()
        assertEquals(
            listOf(start.plusSeconds(100) to start.plusSeconds(120), start.plusSeconds(1520) to start.plusSeconds(1551)),
            session.segments.map { it.startTime to it.endTime }
        )
        assertEquals(start.plusSeconds(4499 + 51), session.endTime)
        assertEquals(4500, store.only<HeartRateRecord>().samples.size)
        assertEquals(session.endTime, store.only<HeartRateRecord>().samples.last().time)
    }

    // Android checks more than the library in this test
    @Test
    fun `refused pauses do not take the training with them`() {
        val store = object : HealthRecords {
            val kept = Store()
            override suspend fun grantedPermissions() = kept.grantedPermissions()
            override suspend fun insert(records: List<Record>) {
                if (records.any { it is ExerciseSessionRecord && it.segments.isNotEmpty() }) throw IllegalArgumentException("segments")
                kept.insert(records)
            }
        }
        assertEquals(
            HealthTransfer.Result("sent", "Es fehlt: Pausen (Health Connect lehnt die Werte ab)."),
            send(training().put("pauses", JSONArray(listOf(10, 45))), store)
        )
        assertEquals(start.plusSeconds(59 + 45), store.kept.only<ExerciseSessionRecord>().endTime)
        assertEquals(8, store.kept.records.size)
    }

    @Test
    fun `a training without its own name is called by the equipment`() {
        val store = Store()
        send(training(), store)
        assertEquals("Crosstrainer", store.only<ExerciseSessionRecord>().title)
    }

    // Only an import can say so, the driver of QZ does not know (it takes the crosstrainer for a treadmill)
    @Test
    fun `an imported training on a treadmill stays one`() {
        val store = Store()
        send(training().put("device", "laufband"), store)
        assertEquals(ExerciseSessionRecord.EXERCISE_TYPE_RUNNING_TREADMILL, store.only<ExerciseSessionRecord>().exerciseType)
        assertEquals("Laufband", store.only<ExerciseSessionRecord>().title)
    }

    @Test
    fun `a training on a bike is cycling`() {
        val store = Store()
        send(training().put("device", "cycling"), store)
        assertEquals(ExerciseSessionRecord.EXERCISE_TYPE_BIKING_STATIONARY, store.only<ExerciseSessionRecord>().exerciseType)
        assertEquals("Cycling", store.only<ExerciseSessionRecord>().title)
    }

    @Test
    fun `sending again replaces everything and doubles nothing`() {
        val store = Store()
        send(training(power = List(60) { 300 }), store)
        val before = store.records.size
        assertEquals("sent", send(training(power = List(90) { 150 }), store).state) // corrected and longer
        assertEquals(before, store.records.size)
        assertEquals(150.0, store.only<PowerRecord>().samples.first().power.inWatts, 0.001)
        assertEquals(start.plusSeconds(89), store.only<ExerciseSessionRecord>().endTime)
    }

    @Test
    fun `two trainings do not replace each other`() {
        val store = Store()
        send(training(), store)
        send(training(id = "20261208T171059Z"), store)
        assertEquals(16, store.records.size)
    }

    @Test
    fun `a refused kind of data is named and the rest arrives`() {
        val store = Store(refuses = mapOf(HeartRateRecord::class to IllegalArgumentException("bpm")))
        val result = send(training(), store)
        assertEquals("sent", result.state)
        assertEquals("Es fehlt: Puls (Health Connect lehnt die Werte ab).", result.message)
        assertFalse(store.has<HeartRateRecord>())
        assertEquals(7, store.records.size)
    }

    @Test
    fun `a kind of data without permission is named and the rest arrives`() {
        val store = Store(granted = without(PowerRecord::class))
        val result = send(training(), store)
        assertEquals("sent", result.state)
        assertEquals("Es fehlt: Leistung (keine Berechtigung).", result.message)
        assertFalse(store.has<PowerRecord>())
        assertEquals(7, store.records.size)
    }

    @Test
    fun `several refused kinds are all named`() {
        val store = Store(refuses = mapOf(HeartRateRecord::class to IOException("gone"), DistanceRecord::class to IllegalArgumentException()))
        assertEquals(
            "Es fehlt: Puls (Health Connect antwortet nicht), Distanz (Health Connect lehnt die Werte ab).",
            send(training(), store).message
        )
    }

    @Test
    fun `without the permission for trainings nothing is written`() {
        val store = Store(granted = without(ExerciseSessionRecord::class))
        val result = send(training(), store)
        assertEquals("failed", result.state)
        assertEquals("Die Berechtigung, Trainings zu schreiben, fehlt.", result.message)
        assertTrue(store.records.isEmpty())
    }

    @Test
    fun `without a session there are no loose values`() {
        val store = Store(refuses = mapOf(ExerciseSessionRecord::class to IOException("gone")))
        val result = send(training(), store)
        assertEquals(HealthTransfer.Result("failed", "Health Connect antwortet nicht."), result)
        assertTrue(store.records.isEmpty())
    }

    @Test
    fun `an error while reading the permissions is a failure with a reason`() {
        val store = object : HealthRecords {
            override suspend fun grantedPermissions(): Set<String> = throw IllegalStateException("no service")
            override suspend fun insert(records: List<Record>) = throw AssertionError("nothing may be written")
        }
        assertEquals(HealthTransfer.Result("failed", "Health Connect meldet einen Fehler."), send(training(), store))
    }

    @Test
    fun `a simulated training is never written`() {
        val store = Store()
        val result = send(training(simulated = true), store)
        assertEquals("failed", result.state)
        assertTrue(store.records.isEmpty())
    }

    @Test
    fun `impossible values are left out and named, missing ones only left out`() {
        val store = Store()
        val result = send(
            training(
                heart = listOf(null, 0, 140, 301, -5),
                power = listOf(null, 0, 150, 100001, -1),
                cadence = listOf(null, 0, 72, 10001, 70)
            ).put("speed", JSONArray(List(5) { 9 })), store
        )
        // No pulse is 0
        assertEquals(
            HealthTransfer.Result(
                "sent", "Es fehlt: Puls (2 ungültige Werte), Leistung (2 ungültige Werte), Tritte (1 ungültiger Wert)."
            ), result
        )
        assertEquals(listOf(140L), store.only<HeartRateRecord>().samples.map { it.beatsPerMinute })
        assertEquals(listOf(0.0, 150.0), store.only<PowerRecord>().samples.map { it.power.inWatts })
        assertEquals(listOf(0.0, 72.0, 70.0), store.only<CyclingPedalingCadenceRecord>().samples.map { it.revolutionsPerMinute })
    }

    @Test
    fun `what was not measured is neither written nor named`() {
        val store = Store()
        val result = send(training(heart = List(60) { null }, distance = 0.0, calories = 0.0), store)
        assertEquals(HealthTransfer.Result("sent", ""), result)
        assertFalse(store.has<HeartRateRecord>())
        assertFalse(store.has<DistanceRecord>())
        assertFalse(store.has<TotalCaloriesBurnedRecord>())
        assertFalse(store.has<ActiveCaloriesBurnedRecord>())
    }

    @Test
    fun `a training of a single second is long enough`() {
        val store = Store()
        val one = training(heart = listOf(140), power = listOf(150), cadence = listOf(72))
        assertEquals("sent", send(one, store).state)
        assertEquals(start.plusSeconds(1), store.only<ExerciseSessionRecord>().endTime)
    }

    // The clocks go back between start and end
    @Test
    fun `start and end have the time zone of their moment`() {
        val zone = java.util.TimeZone.getDefault()
        try {
            java.util.TimeZone.setDefault(java.util.TimeZone.getTimeZone("Europe/Berlin"))
            val store = Store()
            val night = training().put("start", Instant.parse("2026-10-25T00:59:30Z").epochSecond)
            send(night, store)
            assertEquals(7200, store.only<ExerciseSessionRecord>().startZoneOffset!!.totalSeconds)
            assertEquals(3600, store.only<ExerciseSessionRecord>().endZoneOffset!!.totalSeconds)
        } finally {
            java.util.TimeZone.setDefault(zone)
        }
    }

    // ── The question for permissions ──────────────────────────────────────────

    @Test
    fun `a question that ended without an answer does not block the next one`() {
        val prompt = PermissionPrompt()
        assertTrue(prompt.mayAsk())
        prompt.opened()
        assertFalse(prompt.mayAsk()) // never two at once
        prompt.closed()
        assertTrue(prompt.mayAsk())
        prompt.opened() // the app ends here: nothing is stored, the next start has a new object
        assertTrue(PermissionPrompt().mayAsk())
    }

    // After two refusals Android closes the question at once without showing it
    @Test
    fun `a question that nobody can have answered counts as locked`() {
        val prompt = PermissionPrompt()
        assertTrue(prompt.isLocked(grantedMore = false, milliseconds = 400))
        assertFalse(prompt.isLocked(grantedMore = false, milliseconds = 5000)) // read and refused
        assertFalse(prompt.isLocked(grantedMore = true, milliseconds = 400))
    }
}
