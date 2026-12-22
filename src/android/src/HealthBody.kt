package org.cagnulen.qdomyoszwift

import androidx.health.connect.client.permission.HealthPermission
import androidx.health.connect.client.records.HeightRecord
import androidx.health.connect.client.records.Record
import androidx.health.connect.client.records.WeightRecord
import androidx.health.connect.client.records.metadata.Metadata
import androidx.health.connect.client.units.Length
import androidx.health.connect.client.units.Mass
import kotlinx.coroutines.withTimeout
import org.json.JSONArray
import org.json.JSONObject
import java.time.Instant
import java.time.ZoneId
import kotlin.reflect.KClass

/** Health Connect as far as weight and height need it, in tests a list of records. */
interface BodyRecords {
    suspend fun grantedPermissions(): Set<String>

    /** The last ones up to now. */
    suspend fun newest(type: KClass<out Record>): List<Record>
    suspend fun insert(records: List<Record>)
}

/** Weight and height, the only data that Mobeatz reads. What becomes of them is decided in bodysync.cpp. */
object HealthBody {
    /** id: also in bodysync.cpp and part of the ids in Health Connect, never change it. */
    private class Kind(val id: String, val name: String, val type: KClass<out Record>) {
        val read = HealthPermission.getReadPermission(type)
        val write = HealthPermission.getWritePermission(type)
    }

    private val kinds = listOf(
        Kind("weight", "Gewicht", WeightRecord::class),
        Kind("height", "Größe", HeightRecord::class)
    )
    private const val TIMEOUT_MS = 10_000L

    fun permissions(): Set<String> = kinds.flatMap { listOf(it.read, it.write) }.toSet()

    /** In German. */
    fun missing(granted: Set<String>): List<String> = kinds.flatMap { kind ->
        listOf(kind.read to "${kind.name} lesen", kind.write to "${kind.name} schreiben")
    }.filter { it.first !in granted }.map { it.second }

    /** See HealthConnect::bodyRead(). A kind without any permission or with an error is left out. */
    suspend fun read(source: BodyRecords, ownPackage: String, log: (String, Throwable) -> Unit = { _, _ -> }): JSONObject {
        val body = JSONObject()
        val granted = withTimeout(TIMEOUT_MS) { source.grantedPermissions() }
        for (kind in kinds) {
            if (kind.read !in granted && kind.write !in granted) {
                continue
            }
            try {
                val records = if (kind.read in granted) withTimeout(TIMEOUT_MS) { source.newest(kind.type) } else emptyList()
                body.put(
                    kind.id,
                    JSONObject().put("canWrite", kind.write in granted).put("entries", JSONArray(records.map { entry(it, ownPackage) }))
                )
            } catch (e: Exception) {
                log("${kind.id} not read", e)
            }
        }
        return body
    }

    /** entry: see HealthConnect::writeBody(). */
    suspend fun write(entry: JSONObject, target: BodyRecords) {
        val time = Instant.ofEpochMilli(entry.getLong("time"))
        val offset = ZoneId.systemDefault().rules.getOffset(time)
        val value = entry.getDouble("value")
        val kind = entry.getString("kind")
        // One id for each change: written twice it is still one entry
        val metadata = Metadata(
            clientRecordId = "mobeatz-$kind-${entry.getLong("changed")}",
            clientRecordVersion = System.currentTimeMillis(),
            recordingMethod = Metadata.RECORDING_METHOD_MANUAL_ENTRY
        )
        val record = if (kind == "weight") WeightRecord(time, offset, Mass.kilograms(value), metadata)
            else HeightRecord(time, offset, Length.meters(value / 100), metadata)
        withTimeout(TIMEOUT_MS) { target.insert(listOf(record)) }
    }

    private fun entry(record: Record, ownPackage: String): JSONObject {
        val (value, time) = when (record) {
            is WeightRecord -> record.weight.inKilograms to record.time
            is HeightRecord -> record.height.inMeters * 100 to record.time
            else -> throw IllegalArgumentException("neither weight nor height")
        }
        return JSONObject().put("value", value).put("time", time.toEpochMilli())
            .put("own", record.metadata.dataOrigin.packageName == ownPackage)
    }
}
