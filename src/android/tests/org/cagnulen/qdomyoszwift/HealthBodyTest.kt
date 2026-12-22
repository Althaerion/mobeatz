package org.cagnulen.qdomyoszwift

import androidx.health.connect.client.permission.HealthPermission
import androidx.health.connect.client.records.HeightRecord
import androidx.health.connect.client.records.Record
import androidx.health.connect.client.records.WeightRecord
import androidx.health.connect.client.records.metadata.DataOrigin
import androidx.health.connect.client.records.metadata.Metadata
import androidx.health.connect.client.units.Length
import androidx.health.connect.client.units.Mass
import kotlinx.coroutines.runBlocking
import org.json.JSONObject
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import java.time.Instant
import kotlin.reflect.KClass

/** Weight and height between the app and Health Connect. */
class HealthBodyTest {

    private class Store(var granted: Set<String> = HealthBody.permissions()) : BodyRecords {
        val records = mutableListOf<Record>()
        var refuses: KClass<out Record>? = null

        override suspend fun grantedPermissions() = granted
        override suspend fun newest(type: KClass<out Record>): List<Record> {
            if (type == refuses) throw IllegalStateException("database error")
            if (HealthPermission.getReadPermission(type) !in granted) throw SecurityException("not granted")
            return records.filter { it::class == type }
        }
        override suspend fun insert(records: List<Record>) {
            this.records += records
        }
    }

    private val time = Instant.parse("2026-12-20T07:30:00.250Z")
    private fun from(app: String) = Metadata(dataOrigin = DataOrigin(app))
    private fun read(store: Store) = runBlocking { HealthBody.read(store, "app.mobeatz") }

    @Test
    fun `reads the entries with their time and origin`() {
        val store = Store()
        store.records += WeightRecord(time, null, Mass.kilograms(82.4), from("com.example.scale"))
        store.records += WeightRecord(time.minusSeconds(60), null, Mass.kilograms(83.0), from("app.mobeatz"))
        store.records += HeightRecord(time, null, Length.meters(1.83), from("com.example.scale"))
        val body = read(store)
        val weight = body.getJSONObject("weight")
        assertTrue(weight.getBoolean("canWrite"))
        val entries = weight.getJSONArray("entries")
        assertEquals(2, entries.length())
        assertEquals(82.4, entries.getJSONObject(0).getDouble("value"), 0.0001)
        assertEquals(time.toEpochMilli(), entries.getJSONObject(0).getLong("time"))
        assertFalse(entries.getJSONObject(0).getBoolean("own"))
        assertTrue(entries.getJSONObject(1).getBoolean("own"))
        assertEquals(183.0, body.getJSONObject("height").getJSONArray("entries").getJSONObject(0).getDouble("value"), 0.0001)
    }

    @Test
    fun `each permission counts on its own`() {
        val store = Store(setOf(HealthPermission.getWritePermission(WeightRecord::class), HealthPermission.getReadPermission(HeightRecord::class)))
        assertEquals(listOf("Gewicht lesen", "Größe schreiben"), HealthBody.missing(store.granted))
        store.records += WeightRecord(time, null, Mass.kilograms(82.4), from("com.example.scale"))
        store.records += HeightRecord(time, null, Length.meters(1.83), from("com.example.scale"))
        val body = read(store)
        assertTrue(body.getJSONObject("weight").getBoolean("canWrite"))
        assertEquals(0, body.getJSONObject("weight").getJSONArray("entries").length())
        assertFalse(body.getJSONObject("height").getBoolean("canWrite"))
        assertEquals(1, body.getJSONObject("height").getJSONArray("entries").length())
        store.granted = emptySet()
        assertEquals(0, read(store).length())
    }

    // Else the app would write without knowing what is there
    @Test
    fun `what cannot be read because of an error is left out`() {
        val store = Store()
        store.refuses = WeightRecord::class
        val body = read(store)
        assertFalse(body.has("weight"))
        assertTrue(body.has("height"))
    }

    @Test
    fun `writes an entry with the time and the name of the change`() {
        val store = Store()
        fun write(kind: String, value: Double) = runBlocking {
            HealthBody.write(
                JSONObject().put("kind", kind).put("value", value).put("time", time.toEpochMilli()).put("changed", 1798000000000), store
            )
        }
        write("weight", 82.4)
        write("height", 183.0)
        val weight = store.records[0] as WeightRecord
        assertEquals(82.4, weight.weight.inKilograms, 0.0001)
        assertEquals(time, weight.time)
        assertEquals("mobeatz-weight-1798000000000", weight.metadata.clientRecordId)
        assertEquals(Metadata.RECORDING_METHOD_MANUAL_ENTRY, weight.metadata.recordingMethod)
        val height = store.records[1] as HeightRecord
        assertEquals(1.83, height.height.inMeters, 0.0001)
        assertEquals("mobeatz-height-1798000000000", height.metadata.clientRecordId)
    }

    @Test
    fun `the trainings do not need these permissions`() {
        assertTrue(HealthTransfer.permissions().intersect(HealthBody.permissions()).isEmpty())
        assertEquals(4, HealthBody.permissions().size)
        assertEquals(emptyList<String>(), HealthTransfer.missing(HealthTransfer.permissions()))
    }
}
