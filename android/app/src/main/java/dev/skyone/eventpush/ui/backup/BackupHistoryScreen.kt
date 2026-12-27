package dev.skyone.eventpush.ui.backup

import android.content.ClipData
import android.content.ClipboardManager
import android.content.Context
import androidx.compose.animation.AnimatedVisibility
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.ArrowBack
import androidx.compose.material.icons.outlined.Backup
import androidx.compose.material.icons.outlined.Cancel
import androidx.compose.material.icons.outlined.CheckCircle
import androidx.compose.material.icons.outlined.ContentCopy
import androidx.compose.material.icons.outlined.DeleteOutline
import androidx.compose.material.icons.outlined.Dns
import androidx.compose.material.icons.outlined.RemoveCircleOutline
import androidx.compose.material.icons.outlined.Schedule
import androidx.compose.material.icons.outlined.Tune
import androidx.compose.material.icons.outlined.WarningAmber
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.FilterChip
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.ModalBottomSheet
import androidx.compose.material3.OutlinedCard
import androidx.compose.material3.Scaffold
import androidx.compose.material3.SnackbarHost
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.Surface
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TopAppBar
import androidx.compose.material3.rememberModalBottomSheetState
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.lifecycle.ViewModel
import androidx.lifecycle.ViewModelProvider
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import androidx.lifecycle.viewmodel.compose.viewModel
import dev.skyone.eventpush.AppContainer
import dev.skyone.eventpush.data.db.MessageEntity
import dev.skyone.eventpush.events.BackupReportEventHandler
import dev.skyone.eventpush.events.BackupReportPayload
import dev.skyone.eventpush.events.BackupStatus
import dev.skyone.eventpush.events.BackupTask
import dev.skyone.eventpush.events.BackupTaskStatus
import dev.skyone.eventpush.ui.common.formatDurationSecs
import dev.skyone.eventpush.ui.common.formatTimeRange
import dev.skyone.eventpush.ui.common.formatTimestamp
import dev.skyone.eventpush.ui.theme.rememberStatusTone
import dev.skyone.eventpush.ui.theme.rememberTaskStatusColor
import kotlinx.coroutines.launch

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun BackupHistoryScreen(
    container: AppContainer,
    highlightId: String?,
    onNavigateBack: () -> Unit,
) {
    val context = LocalContext.current
    val vm: BackupHistoryViewModel = viewModel(
        factory = object : ViewModelProvider.Factory {
            @Suppress("UNCHECKED_CAST")
            override fun <T : ViewModel> create(modelClass: Class<T>): T =
                BackupHistoryViewModel(container) as T
        },
    )
    val state by vm.uiState.collectAsStateWithLifecycle()
    val listState = rememberLazyListState()
    val snackbarHostState = remember { SnackbarHostState() }
    val scope = rememberCoroutineScope()

    var showTypeSettings by remember { mutableStateOf(false) }
    var showClearConfirm by remember { mutableStateOf(false) }
    var expandedIds by remember { mutableStateOf(setOf<String>()) }
    var activeHighlightId by remember(highlightId) { mutableStateOf(highlightId) }

    LaunchedEffect(highlightId, state.items, state.totalCount) {
        val targetId = highlightId ?: return@LaunchedEffect
        val index = state.items.indexOfFirst { it.entity.id == targetId }
        if (index >= 0) {
            listState.animateScrollToItem(index)
            expandedIds = expandedIds + targetId
            vm.markAsRead(targetId)
        } else if (state.filter != BackupFilter.ALL && state.totalCount > 0) {
            vm.setFilter(BackupFilter.ALL)
        }
    }

    Scaffold(
        topBar = {
            TopAppBar(
                title = { Text("备份通知") },
                navigationIcon = {
                    IconButton(onClick = onNavigateBack) {
                        Icon(Icons.AutoMirrored.Filled.ArrowBack, contentDescription = "返回")
                    }
                },
                actions = {
                    IconButton(onClick = { showTypeSettings = true }) {
                        Icon(Icons.Outlined.Tune, contentDescription = "消息设置")
                    }
                },
            )
        },
        snackbarHost = { SnackbarHost(snackbarHostState) },
    ) { padding ->
        Column(
            modifier = Modifier
                .fillMaxSize()
                .padding(padding),
        ) {
            if (state.totalCount > 0) {
                Row(
                    modifier = Modifier
                        .fillMaxWidth()
                        .padding(horizontal = 16.dp, vertical = 4.dp),
                    horizontalArrangement = Arrangement.spacedBy(8.dp),
                ) {
                    FilterChip(
                        selected = state.filter == BackupFilter.ALL,
                        onClick = { vm.setFilter(BackupFilter.ALL) },
                        label = { Text("全部") },
                    )
                    FilterChip(
                        selected = state.filter == BackupFilter.SUCCESS,
                        onClick = { vm.setFilter(BackupFilter.SUCCESS) },
                        label = { Text("成功") },
                    )
                    FilterChip(
                        selected = state.filter == BackupFilter.ISSUES,
                        onClick = { vm.setFilter(BackupFilter.ISSUES) },
                        label = {
                            Text(
                                if (state.issueCount > 0) "异常 (${state.issueCount})" else "异常",
                            )
                        },
                    )
                }
            }

            if (state.items.isEmpty()) {
                Box(
                    modifier = Modifier
                        .fillMaxWidth()
                        .weight(1f),
                    contentAlignment = Alignment.Center,
                ) {
                    Column(
                        horizontalAlignment = Alignment.CenterHorizontally,
                        verticalArrangement = Arrangement.spacedBy(10.dp),
                    ) {
                        Icon(
                            imageVector = Icons.Outlined.Backup,
                            contentDescription = null,
                            tint = MaterialTheme.colorScheme.onSurfaceVariant.copy(alpha = 0.5f),
                            modifier = Modifier.size(40.dp),
                        )
                        Text(
                            text = if (state.totalCount == 0) "暂无备份记录" else "没有匹配的记录",
                            style = MaterialTheme.typography.bodyLarge,
                            color = MaterialTheme.colorScheme.onSurfaceVariant,
                        )
                    }
                }
            } else {
                LazyColumn(
                    state = listState,
                    modifier = Modifier
                        .fillMaxWidth()
                        .weight(1f),
                    contentPadding = PaddingValues(horizontal = 16.dp, vertical = 12.dp),
                    verticalArrangement = Arrangement.spacedBy(12.dp),
                ) {
                    items(state.items, key = { it.entity.id }) { item ->
                        val isExpanded = expandedIds.contains(item.entity.id)
                        val isHighlighted = activeHighlightId == item.entity.id
                        val toggleExpand = {
                            if (!item.entity.isRead) vm.markAsRead(item.entity.id)
                            activeHighlightId = null
                            expandedIds = if (isExpanded) {
                                expandedIds - item.entity.id
                            } else {
                                expandedIds + item.entity.id
                            }
                        }

                        if (item.payload != null) {
                            BackupReportCard(
                                entity = item.entity,
                                payload = item.payload,
                                isExpanded = isExpanded,
                                isHighlighted = isHighlighted,
                                onToggleExpand = toggleExpand,
                                onCopy = {
                                    copyBackupReportToClipboard(context, item.entity, item.payload)
                                    scope.launch { snackbarHostState.showSnackbar("已复制") }
                                },
                                onDelete = { vm.deleteMessage(item.entity.id) },
                            )
                        } else {
                            FallbackBackupCard(
                                entity = item.entity,
                                isHighlighted = isHighlighted,
                                onToggleExpand = toggleExpand,
                                onDelete = { vm.deleteMessage(item.entity.id) },
                            )
                        }
                    }
                }
            }
        }
    }

    if (showTypeSettings) {
        val sheetState = rememberModalBottomSheetState()
        ModalBottomSheet(
            onDismissRequest = { showTypeSettings = false },
            sheetState = sheetState,
        ) {
            Column(
                modifier = Modifier
                    .fillMaxWidth()
                    .padding(horizontal = 20.dp)
                    .padding(bottom = 28.dp),
                verticalArrangement = Arrangement.spacedBy(12.dp),
            ) {
                Text(
                    text = "备份通知设置",
                    style = MaterialTheme.typography.titleMedium,
                )
                Row(
                    modifier = Modifier.fillMaxWidth(),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    Column(modifier = Modifier.weight(1f)) {
                        Text("显示通知", style = MaterialTheme.typography.bodyLarge)
                        Text(
                            text = "关闭后仍保留消息记录",
                            style = MaterialTheme.typography.bodySmall,
                            color = MaterialTheme.colorScheme.onSurfaceVariant,
                        )
                    }
                    Switch(
                        checked = state.notifyEnabled,
                        onCheckedChange = vm::setNotifyEnabled,
                    )
                }

                HorizontalDivider()

                Row(
                    modifier = Modifier
                        .fillMaxWidth()
                        .clickable(enabled = state.totalCount > 0) {
                            showTypeSettings = false
                            showClearConfirm = true
                        }
                        .padding(vertical = 10.dp),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    Icon(
                        imageVector = Icons.Outlined.DeleteOutline,
                        contentDescription = null,
                        tint = if (state.totalCount > 0) {
                            MaterialTheme.colorScheme.error
                        } else {
                            MaterialTheme.colorScheme.onSurfaceVariant
                        },
                    )
                    Spacer(modifier = Modifier.width(12.dp))
                    Text(
                        text = "清空消息记录",
                        color = if (state.totalCount > 0) {
                            MaterialTheme.colorScheme.error
                        } else {
                            MaterialTheme.colorScheme.onSurfaceVariant
                        },
                    )
                }
            }
        }
    }

    if (showClearConfirm) {
        AlertDialog(
            onDismissRequest = { showClearConfirm = false },
            title = { Text("清空消息记录") },
            text = { Text("将删除所有已保存的备份通知，无法恢复。") },
            confirmButton = {
                TextButton(
                    onClick = {
                        vm.clearAll()
                        showClearConfirm = false
                    },
                ) {
                    Text("清空", color = MaterialTheme.colorScheme.error)
                }
            },
            dismissButton = {
                TextButton(onClick = { showClearConfirm = false }) {
                    Text("取消")
                }
            },
        )
    }
}

@Composable
private fun BackupReportCard(
    entity: MessageEntity,
    payload: BackupReportPayload,
    isExpanded: Boolean,
    isHighlighted: Boolean,
    onToggleExpand: () -> Unit,
    onCopy: () -> Unit,
    onDelete: () -> Unit,
) {
    val tone = rememberStatusTone(payload.status)
    val containerColor = if (isHighlighted) {
        MaterialTheme.colorScheme.primaryContainer.copy(alpha = 0.45f)
    } else {
        MaterialTheme.colorScheme.surface
    }
    val border = if (isHighlighted) {
        BorderStroke(1.5.dp, MaterialTheme.colorScheme.primary)
    } else {
        CardDefaults.outlinedCardBorder()
    }

    val statusIcon = when (payload.status) {
        BackupStatus.SUCCESS -> Icons.Outlined.CheckCircle
        BackupStatus.PARTIAL -> Icons.Outlined.WarningAmber
        BackupStatus.FAILED -> Icons.Outlined.Cancel
    }

    val okCount = remember(payload.tasks) {
        payload.tasks.count { it.status == BackupTaskStatus.SUCCESS }
    }
    val failCount = remember(payload.tasks) {
        payload.tasks.count { it.status == BackupTaskStatus.FAILED }
    }
    val skipCount = remember(payload.tasks) {
        payload.tasks.count { it.status == BackupTaskStatus.SKIPPED }
    }
    val effectiveDuration = payload.effectiveDurationSecs()
    val timeRange = remember(payload.startedAt, payload.finishedAt) {
        formatTimeRange(payload.startedAt, payload.finishedAt)
    }

    OutlinedCard(
        onClick = onToggleExpand,
        colors = CardDefaults.outlinedCardColors(containerColor = containerColor),
        border = border,
        modifier = Modifier.fillMaxWidth(),
    ) {
        Column(
            modifier = Modifier
                .fillMaxWidth()
                .padding(16.dp),
            verticalArrangement = Arrangement.spacedBy(12.dp),
        ) {
            // 1. Header row: unread dot + status badge + time
            Row(
                modifier = Modifier.fillMaxWidth(),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                if (!entity.isRead) {
                    Box(
                        modifier = Modifier
                            .size(8.dp)
                            .clip(CircleShape)
                            .background(MaterialTheme.colorScheme.primary),
                    )
                    Spacer(modifier = Modifier.width(8.dp))
                }
                Surface(
                    color = tone.container,
                    shape = CircleShape,
                ) {
                    Row(
                        modifier = Modifier.padding(horizontal = 10.dp, vertical = 4.dp),
                        verticalAlignment = Alignment.CenterVertically,
                        horizontalArrangement = Arrangement.spacedBy(5.dp),
                    ) {
                        Icon(
                            imageVector = statusIcon,
                            contentDescription = null,
                            tint = tone.onContainer,
                            modifier = Modifier.size(15.dp),
                        )
                        Text(
                            text = BackupReportEventHandler.statusLabel(payload.status),
                            style = MaterialTheme.typography.labelMedium,
                            fontWeight = FontWeight.Medium,
                            color = tone.onContainer,
                        )
                    }
                }
                Spacer(modifier = Modifier.weight(1f))
                Text(
                    text = formatTimestamp(entity.createdAt),
                    style = MaterialTheme.typography.labelSmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                )
            }

            // 2. Host & key metrics row
            Row(
                modifier = Modifier.fillMaxWidth(),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.SpaceBetween,
            ) {
                Row(
                    modifier = Modifier.weight(1f),
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(8.dp),
                ) {
                    Icon(
                        imageVector = Icons.Outlined.Dns,
                        contentDescription = null,
                        tint = MaterialTheme.colorScheme.onSurfaceVariant,
                        modifier = Modifier.size(18.dp),
                    )
                    Text(
                        text = payload.host,
                        style = MaterialTheme.typography.titleMedium,
                        fontWeight = FontWeight.SemiBold,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis,
                    )
                }

                Spacer(modifier = Modifier.width(12.dp))

                Row(
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(10.dp),
                ) {
                    if (effectiveDuration != null) {
                        Row(
                            verticalAlignment = Alignment.CenterVertically,
                            horizontalArrangement = Arrangement.spacedBy(4.dp),
                        ) {
                            Icon(
                                imageVector = Icons.Outlined.Schedule,
                                contentDescription = null,
                                tint = MaterialTheme.colorScheme.onSurfaceVariant,
                                modifier = Modifier.size(14.dp),
                            )
                            Text(
                                text = formatDurationSecs(effectiveDuration),
                                style = MaterialTheme.typography.labelMedium,
                                fontFamily = FontFamily.Monospace,
                                color = MaterialTheme.colorScheme.onSurfaceVariant,
                            )
                        }
                    }
                    if (payload.tasks.isNotEmpty()) {
                        Text(
                            text = "$okCount/${payload.tasks.size}",
                            style = MaterialTheme.typography.labelMedium,
                            fontFamily = FontFamily.Monospace,
                            fontWeight = FontWeight.Medium,
                            color = tone.accent,
                        )
                    }
                }
            }

            // 3. Segmented health bar
            if (payload.tasks.isNotEmpty()) {
                TaskHealthBar(
                    okCount = okCount,
                    failCount = failCount,
                    skipCount = skipCount,
                )
            }

            // 4. Optional top-level message
            val topMessage = payload.message?.trim()?.takeIf { it.isNotEmpty() }
            if (topMessage != null) {
                Text(
                    text = topMessage,
                    style = MaterialTheme.typography.bodySmall,
                    color = if (payload.status == BackupStatus.FAILED) {
                        MaterialTheme.colorScheme.error
                    } else {
                        MaterialTheme.colorScheme.onSurfaceVariant
                    },
                    maxLines = if (isExpanded) Int.MAX_VALUE else 2,
                    overflow = TextOverflow.Ellipsis,
                )
            }

            // 5. Task list
            if (payload.tasks.isNotEmpty()) {
                val (visibleTasks, hiddenCount) = remember(payload.tasks, isExpanded) {
                    if (isExpanded || payload.tasks.size <= 5) {
                        payload.tasks to 0
                    } else {
                        val failed = payload.tasks.filter { it.status == BackupTaskStatus.FAILED }
                        val others = payload.tasks.filter { it.status != BackupTaskStatus.FAILED }
                        val preview = (failed + others).take(4)
                        preview to (payload.tasks.size - preview.size)
                    }
                }

                Surface(
                    color = MaterialTheme.colorScheme.surfaceContainerLow,
                    shape = RoundedCornerShape(12.dp),
                    modifier = Modifier.fillMaxWidth(),
                ) {
                    Column(
                        modifier = Modifier
                            .fillMaxWidth()
                            .padding(12.dp),
                        verticalArrangement = Arrangement.spacedBy(8.dp),
                    ) {
                        visibleTasks.forEach { task ->
                            BackupTaskRow(task = task, isExpanded = isExpanded)
                        }
                        if (hiddenCount > 0) {
                            Text(
                                text = "还有 $hiddenCount 项",
                                style = MaterialTheme.typography.labelSmall,
                                color = MaterialTheme.colorScheme.primary,
                                modifier = Modifier.padding(top = 2.dp),
                            )
                        }
                    }
                }
            }

            // 6. Expandable details & actions
            AnimatedVisibility(visible = isExpanded) {
                Column(
                    modifier = Modifier.fillMaxWidth(),
                    verticalArrangement = Arrangement.spacedBy(10.dp),
                ) {
                    HorizontalDivider(
                        color = MaterialTheme.colorScheme.outlineVariant.copy(alpha = 0.6f),
                    )

                    if (timeRange != null) {
                        Row(
                            verticalAlignment = Alignment.CenterVertically,
                            horizontalArrangement = Arrangement.spacedBy(6.dp),
                        ) {
                            Icon(
                                imageVector = Icons.Outlined.Schedule,
                                contentDescription = null,
                                tint = MaterialTheme.colorScheme.onSurfaceVariant,
                                modifier = Modifier.size(14.dp),
                            )
                            Text(
                                text = timeRange,
                                style = MaterialTheme.typography.bodySmall,
                                fontFamily = FontFamily.Monospace,
                                color = MaterialTheme.colorScheme.onSurfaceVariant,
                            )
                        }
                    }

                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        verticalAlignment = Alignment.CenterVertically,
                        horizontalArrangement = Arrangement.SpaceBetween,
                    ) {
                        if (!entity.source.isNullOrBlank()) {
                            Surface(
                                color = MaterialTheme.colorScheme.surfaceVariant,
                                shape = MaterialTheme.shapes.small,
                            ) {
                                Text(
                                    text = entity.source,
                                    style = MaterialTheme.typography.labelSmall,
                                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                                    modifier = Modifier.padding(horizontal = 8.dp, vertical = 3.dp),
                                )
                            }
                        } else {
                            Spacer(modifier = Modifier.height(1.dp))
                        }

                        Row {
                            IconButton(onClick = onCopy, modifier = Modifier.size(32.dp)) {
                                Icon(
                                    imageVector = Icons.Outlined.ContentCopy,
                                    contentDescription = "复制",
                                    modifier = Modifier.size(18.dp),
                                )
                            }
                            IconButton(onClick = onDelete, modifier = Modifier.size(32.dp)) {
                                Icon(
                                    imageVector = Icons.Outlined.DeleteOutline,
                                    contentDescription = "删除",
                                    modifier = Modifier.size(18.dp),
                                )
                            }
                        }
                    }
                }
            }
        }
    }
}

@Composable
private fun TaskHealthBar(
    okCount: Int,
    failCount: Int,
    skipCount: Int,
) {
    val okColor = rememberTaskStatusColor(BackupTaskStatus.SUCCESS)
    val failColor = rememberTaskStatusColor(BackupTaskStatus.FAILED)
    val skipColor = MaterialTheme.colorScheme.outlineVariant

    Row(
        modifier = Modifier
            .fillMaxWidth()
            .height(4.dp)
            .clip(CircleShape),
        horizontalArrangement = Arrangement.spacedBy(2.dp),
    ) {
        if (okCount > 0) {
            Box(
                modifier = Modifier
                    .weight(okCount.toFloat())
                    .fillMaxHeight()
                    .background(okColor),
            )
        }
        if (failCount > 0) {
            Box(
                modifier = Modifier
                    .weight(failCount.toFloat())
                    .fillMaxHeight()
                    .background(failColor),
            )
        }
        if (skipCount > 0) {
            Box(
                modifier = Modifier
                    .weight(skipCount.toFloat())
                    .fillMaxHeight()
                    .background(skipColor),
            )
        }
    }
}

@Composable
private fun BackupTaskRow(
    task: BackupTask,
    isExpanded: Boolean,
) {
    val statusColor = rememberTaskStatusColor(task.status)
    val statusIcon = when (task.status) {
        BackupTaskStatus.SUCCESS -> Icons.Outlined.CheckCircle
        BackupTaskStatus.FAILED -> Icons.Outlined.Cancel
        BackupTaskStatus.SKIPPED -> Icons.Outlined.RemoveCircleOutline
    }

    Row(
        modifier = Modifier.fillMaxWidth(),
        verticalAlignment = Alignment.Top,
        horizontalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        Icon(
            imageVector = statusIcon,
            contentDescription = null,
            tint = statusColor,
            modifier = Modifier
                .padding(top = 2.dp)
                .size(16.dp),
        )
        Column(
            modifier = Modifier.weight(1f),
            verticalArrangement = Arrangement.spacedBy(2.dp),
        ) {
            Text(
                text = task.name,
                style = MaterialTheme.typography.bodyMedium,
                fontWeight = FontWeight.Medium,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
            val msg = task.message?.trim()?.takeIf { it.isNotEmpty() }
            if (msg != null) {
                Text(
                    text = msg,
                    style = MaterialTheme.typography.bodySmall,
                    color = if (task.status == BackupTaskStatus.FAILED) {
                        MaterialTheme.colorScheme.error
                    } else {
                        MaterialTheme.colorScheme.onSurfaceVariant
                    },
                    maxLines = if (isExpanded) Int.MAX_VALUE else 1,
                    overflow = TextOverflow.Ellipsis,
                )
            }
        }
        task.durationSecs?.let { secs ->
            Text(
                text = formatDurationSecs(secs),
                style = MaterialTheme.typography.labelMedium,
                fontFamily = FontFamily.Monospace,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
                modifier = Modifier.padding(top = 1.dp),
            )
        }
    }
}

@Composable
private fun FallbackBackupCard(
    entity: MessageEntity,
    isHighlighted: Boolean,
    onToggleExpand: () -> Unit,
    onDelete: () -> Unit,
) {
    val containerColor = if (isHighlighted) {
        MaterialTheme.colorScheme.primaryContainer.copy(alpha = 0.45f)
    } else {
        MaterialTheme.colorScheme.surface
    }
    OutlinedCard(
        onClick = onToggleExpand,
        colors = CardDefaults.outlinedCardColors(containerColor = containerColor),
        modifier = Modifier.fillMaxWidth(),
    ) {
        Column(
            modifier = Modifier
                .fillMaxWidth()
                .padding(16.dp),
            verticalArrangement = Arrangement.spacedBy(6.dp),
        ) {
            Row(
                modifier = Modifier.fillMaxWidth(),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Text(
                    text = entity.title.ifBlank { "备份通知" },
                    style = MaterialTheme.typography.titleSmall,
                    modifier = Modifier.weight(1f),
                )
                Text(
                    text = formatTimestamp(entity.createdAt),
                    style = MaterialTheme.typography.labelSmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                )
            }
            Text(
                text = entity.body,
                style = MaterialTheme.typography.bodyMedium,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.End,
            ) {
                IconButton(onClick = onDelete, modifier = Modifier.size(32.dp)) {
                    Icon(
                        imageVector = Icons.Outlined.DeleteOutline,
                        contentDescription = "删除",
                        modifier = Modifier.size(18.dp),
                    )
                }
            }
        }
    }
}

private fun copyBackupReportToClipboard(
    context: Context,
    entity: MessageEntity,
    payload: BackupReportPayload,
) {
    val text = buildString {
        append(BackupReportEventHandler.statusLabel(payload.status))
        append(" · ")
        append(payload.host)
        formatTimeRange(payload.startedAt, payload.finishedAt)?.let { range ->
            append('\n')
            append(range)
        }
        payload.effectiveDurationSecs()?.let { secs ->
            append('\n')
            append("耗时: ")
            append(formatDurationSecs(secs))
        }
        val msg = payload.message?.trim()?.takeIf { it.isNotEmpty() }
        if (msg != null) {
            append('\n')
            append(msg)
        }
        payload.tasks.forEach { task ->
            append('\n')
            val mark = when (task.status) {
                BackupTaskStatus.SUCCESS -> "✓"
                BackupTaskStatus.FAILED -> "✗"
                BackupTaskStatus.SKIPPED -> "–"
            }
            append("$mark ${task.name}")
            task.durationSecs?.let { secs ->
                append(" (${formatDurationSecs(secs)})")
            }
            val taskMsg = task.message?.trim()?.takeIf { it.isNotEmpty() }
            if (taskMsg != null) {
                append(" · $taskMsg")
            }
        }
        if (!entity.source.isNullOrBlank()) {
            append("\n来源: ${entity.source}")
        }
    }
    val clipboard = context.getSystemService(ClipboardManager::class.java)
    clipboard?.setPrimaryClip(ClipData.newPlainText("EventPush", text))
}
