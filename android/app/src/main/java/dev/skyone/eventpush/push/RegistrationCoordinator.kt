package dev.skyone.eventpush.push

import kotlinx.coroutines.CompletableDeferred
import java.util.concurrent.atomic.AtomicReference

class RegistrationCoordinator {
    private val pendingRef = AtomicReference<CompletableDeferred<Result<String>>?>(null)

    fun startPending(): CompletableDeferred<Result<String>> {
        val deferred = CompletableDeferred<Result<String>>()
        pendingRef.getAndSet(deferred)?.cancel()
        return deferred
    }

    fun hasPending(): Boolean = pendingRef.get()?.isActive == true

    fun completeEndpoint(endpoint: String): Boolean {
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
