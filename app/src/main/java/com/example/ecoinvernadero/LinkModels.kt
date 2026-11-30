package com.example.ecoinvernadero

data class Telemetry(
    val seq: Long,
    val distanceCm: Int,
    val levelPercent: Int,
    val light: Int,
    val ventPercent: Int,
    val ventOpen: Boolean,
    val alarm: Boolean,
    val siren: Boolean,
    val mode: String,
    val timestamp: Long
)

data class LinkMetrics(
    val latencyMs: Long,
    val packetsSent: Int,
    val packetsReceived: Int,
    val packetLossPercent: Float,
    val queueSize: Int
)

enum class LinkState {
    DISABLED,
    DISCONNECTED,
    CONNECTING,
    CONNECTED,
    RECONNECTING,
    ERROR
}
