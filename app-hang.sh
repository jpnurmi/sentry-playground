#!/bin/sh

SENTRY_FTRACE_EVENTS="sched/sched_switch sched/sched_wakeup sched/sched_waking signal/signal_generate signal/signal_deliver" ~/Projects/sentry/sentry-native-app-hang/scripts/sentry_ftrace.sh ./build/sentry-playground
