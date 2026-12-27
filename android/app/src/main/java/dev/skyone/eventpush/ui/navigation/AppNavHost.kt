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
import dev.skyone.eventpush.events.BackupReportEventHandler
import dev.skyone.eventpush.events.PlainTextEventHandler
import dev.skyone.eventpush.ui.backup.BackupHistoryScreen
import dev.skyone.eventpush.ui.history.PlainTextHistoryScreen
import dev.skyone.eventpush.ui.home.HomeScreen
import dev.skyone.eventpush.ui.settings.SettingsScreen
import dev.skyone.eventpush.ui.setup.SetupScreen
import java.net.URLEncoder

data class DeepLinkTarget(
    val type: String,
    val messageId: String?,
)

private object Routes {
    const val SETUP = "setup"
    const val HOME = "home"
    const val SETTINGS = "settings"
    const val PLAIN_TEXT_HISTORY = "history/plain_text"
    const val PLAIN_TEXT_HISTORY_PATTERN = "$PLAIN_TEXT_HISTORY?highlightId={highlightId}"
    const val BACKUP_HISTORY = "history/backup_report"
    const val BACKUP_HISTORY_PATTERN = "$BACKUP_HISTORY?highlightId={highlightId}"

    fun plainTextHistory(highlightId: String? = null): String {
        if (highlightId.isNullOrBlank()) return PLAIN_TEXT_HISTORY
        val encoded = URLEncoder.encode(highlightId, Charsets.UTF_8.name())
        return "$PLAIN_TEXT_HISTORY?highlightId=$encoded"
    }

    fun backupHistory(highlightId: String? = null): String {
        if (highlightId.isNullOrBlank()) return BACKUP_HISTORY
        val encoded = URLEncoder.encode(highlightId, Charsets.UTF_8.name())
        return "$BACKUP_HISTORY?highlightId=$encoded"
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
        when (target.type) {
            PlainTextEventHandler.TYPE_KEY -> {
                navController.navigate(Routes.plainTextHistory(target.messageId)) {
                    popUpTo(Routes.HOME) { inclusive = false }
                    launchSingleTop = true
                }
            }
            BackupReportEventHandler.TYPE_KEY -> {
                navController.navigate(Routes.backupHistory(target.messageId)) {
                    popUpTo(Routes.HOME) { inclusive = false }
                    launchSingleTop = true
                }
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
                onOpenType = { typeKey ->
                    when (typeKey) {
                        PlainTextEventHandler.TYPE_KEY -> {
                            navController.navigate(Routes.plainTextHistory())
                        }
                        BackupReportEventHandler.TYPE_KEY -> {
                            navController.navigate(Routes.backupHistory())
                        }
                    }
                },
                onOpenSettings = {
                    navController.navigate(Routes.SETTINGS)
                },
            )
        }

        composable(
            route = Routes.PLAIN_TEXT_HISTORY_PATTERN,
            arguments = listOf(
                navArgument("highlightId") {
                    type = NavType.StringType
                    nullable = true
                    defaultValue = null
                },
            ),
        ) { backStackEntry ->
            val highlightId = backStackEntry.arguments?.getString("highlightId")
            PlainTextHistoryScreen(
                container = container,
                highlightId = highlightId,
                onNavigateBack = { navController.popBackStack() },
            )
        }

        composable(
            route = Routes.BACKUP_HISTORY_PATTERN,
            arguments = listOf(
                navArgument("highlightId") {
                    type = NavType.StringType
                    nullable = true
                    defaultValue = null
                },
            ),
        ) { backStackEntry ->
            val highlightId = backStackEntry.arguments?.getString("highlightId")
            BackupHistoryScreen(
                container = container,
                highlightId = highlightId,
                onNavigateBack = { navController.popBackStack() },
            )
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
