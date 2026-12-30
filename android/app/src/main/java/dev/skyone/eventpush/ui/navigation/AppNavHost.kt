// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

package dev.skyone.eventpush.ui.navigation

import androidx.compose.animation.core.tween
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.slideInHorizontally
import androidx.compose.animation.slideOutHorizontally
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import androidx.navigation.NavType
import androidx.navigation.compose.NavHost
import androidx.navigation.compose.composable
import androidx.navigation.compose.rememberNavController
import androidx.navigation.navArgument
import dev.skyone.eventpush.AppContainer
import dev.skyone.eventpush.ui.home.HomeScreen
import dev.skyone.eventpush.ui.settings.SettingsScreen
import dev.skyone.eventpush.ui.setup.SetupScreen
import java.net.URLEncoder

data class DeepLinkTarget(
    val typeId: Int,
    val messageId: String?,
)

private object Routes {
    const val SETUP = "setup"
    const val HOME = "home"
    const val SETTINGS = "settings"
    const val HISTORY_PATTERN = "history/{typeId}?highlightId={highlightId}"

    fun history(typeId: Int, highlightId: String? = null): String {
        val base = "history/$typeId"
        if (highlightId.isNullOrBlank()) return base
        val encoded = URLEncoder.encode(highlightId, Charsets.UTF_8.name())
        return "$base?highlightId=$encoded"
    }
}

@Composable
fun AppNavHost(
    container: AppContainer,
    deepLink: DeepLinkTarget?,
    onDeepLinkConsumed: () -> Unit,
) {
    val isConfigured by container.preferences.isConfiguredFlow
        .collectAsStateWithLifecycle(initialValue = null)

    val configured = isConfigured
    if (configured == null) {
        Box(modifier = Modifier.fillMaxSize(), contentAlignment = Alignment.Center) {
            CircularProgressIndicator()
        }
        return
    }

    val navController = rememberNavController()
    val startDestination = if (configured) Routes.HOME else Routes.SETUP

    LaunchedEffect(configured, deepLink) {
        if (!configured) return@LaunchedEffect
        val target = deepLink ?: return@LaunchedEffect
        if (container.eventTypeRegistry.find(target.typeId) != null) {
            navController.navigate(Routes.history(target.typeId, target.messageId)) {
                popUpTo(Routes.HOME) { inclusive = false }
                launchSingleTop = true
            }
        }
        onDeepLinkConsumed()
    }

    NavHost(
        navController = navController,
        startDestination = startDestination,
        enterTransition = {
            slideInHorizontally(animationSpec = tween(280)) { (it * 0.15f).toInt() } +
                fadeIn(animationSpec = tween(220))
        },
        exitTransition = {
            slideOutHorizontally(animationSpec = tween(280)) { -(it * 0.08f).toInt() } +
                fadeOut(animationSpec = tween(180))
        },
        popEnterTransition = {
            slideInHorizontally(animationSpec = tween(280)) { -(it * 0.08f).toInt() } +
                fadeIn(animationSpec = tween(220))
        },
        popExitTransition = {
            slideOutHorizontally(animationSpec = tween(280)) { (it * 0.15f).toInt() } +
                fadeOut(animationSpec = tween(180))
        },
    ) {
        composable(Routes.SETUP) {
            SetupScreen(
                container = container,
                onSetupComplete = {
                    navController.navigate(Routes.HOME) {
                        popUpTo(Routes.SETUP) { inclusive = true }
                    }
                },
            )
        }

        composable(Routes.HOME) {
            HomeScreen(
                container = container,
                onOpenType = { typeId ->
                    navController.navigate(Routes.history(typeId))
                },
                onOpenSettings = {
                    navController.navigate(Routes.SETTINGS)
                },
            )
        }

        composable(
            route = Routes.HISTORY_PATTERN,
            arguments = listOf(
                navArgument("typeId") {
                    type = NavType.IntType
                },
                navArgument("highlightId") {
                    type = NavType.StringType
                    nullable = true
                    defaultValue = null
                },
            ),
        ) { backStackEntry ->
            val typeId = backStackEntry.arguments?.getInt("typeId") ?: 0
            val highlightId = backStackEntry.arguments?.getString("highlightId")
            val spec = container.eventTypeRegistry.find(typeId)
            if (spec != null) {
                spec.HistoryScreen(
                    container = container,
                    highlightId = highlightId,
                    onNavigateBack = { navController.popBackStack() },
                )
            } else {
                LaunchedEffect(typeId) { navController.popBackStack() }
            }
        }

        composable(Routes.SETTINGS) {
            SettingsScreen(
                container = container,
                onNavigateBack = { navController.popBackStack() },
                onUnbound = {
                    navController.navigate(Routes.SETUP) {
                        popUpTo(0) { inclusive = true }
                    }
                },
            )
        }
    }
}
