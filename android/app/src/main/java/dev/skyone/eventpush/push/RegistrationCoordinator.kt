// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

package dev.skyone.eventpush.push

import kotlinx.coroutines.CompletableDeferred
import java.util.concurrent.atomic.AtomicReference

data class RegisteredEndpoint(
    val url: String,
    val p256dh: String,
    val auth: String,
)

class RegistrationCoordinator {
    private val pendingRef = AtomicReference<CompletableDeferred<Result<RegisteredEndpoint>>?>(null)

    fun startPending(): CompletableDeferred<Result<RegisteredEndpoint>> {
        val deferred = CompletableDeferred<Result<RegisteredEndpoint>>()
        pendingRef.getAndSet(deferred)?.cancel()
        return deferred
    }

    fun hasPending(): Boolean = pendingRef.get()?.isActive == true

    fun completeEndpoint(endpoint: RegisteredEndpoint): Boolean {
        val deferred = pendingRef.getAndSet(null) ?: return false
        return deferred.complete(Result.success(endpoint))
    }

    fun fail(message: String): Boolean {
        val deferred = pendingRef.getAndSet(null) ?: return false
        return deferred.complete(Result.failure(IllegalStateException(message)))
    }

    fun clear() {
        pendingRef.getAndSet(null)?.cancel()
    }
}
