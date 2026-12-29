pragma Singleton
import QtQuick

QtObject {
    function errorColor(isDark) {
        return isDark ? "#F2B8B5" : "#B3261E"
    }

    function statusContainer(status, isDark) {
        if (status === "success") {
            return isDark ? "#133320" : "#E6F4EA"
        }
        if (status === "partial") {
            return isDark ? "#3A280A" : "#FEF3C7"
        }
        return isDark ? "#4A1C1C" : "#FDECEC"
    }

    function statusOnContainer(status, isDark) {
        if (status === "success") {
            return isDark ? "#A8DAB5" : "#137333"
        }
        if (status === "partial") {
            return isDark ? "#FDE68A" : "#92400E"
        }
        return isDark ? "#F2B8B5" : "#B3261E"
    }

    function statusAccent(status, isDark) {
        if (status === "success") {
            return isDark ? "#81C995" : "#1E8E3E"
        }
        if (status === "partial") {
            return isDark ? "#FBBF24" : "#D97706"
        }
        return isDark ? "#F2B8B5" : "#B3261E"
    }

    function taskStatusColor(status, isDark, fallbackColor) {
        if (status === "success") {
            return isDark ? "#81C995" : "#1E8E3E"
        }
        if (status === "failed") {
            return isDark ? "#F2B8B5" : "#B3261E"
        }
        return fallbackColor
    }

    function taskStatusSymbol(status) {
        if (status === "success") {
            return "✓"
        }
        if (status === "failed") {
            return "✗"
        }
        return "–"
    }
}
