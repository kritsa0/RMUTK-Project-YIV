<template>
  <div class="relative z-10">
    <!-- Header -->
    <header class="glass-header">
      <div class="max-w-7xl mx-auto px-4 sm:px-6 lg:px-8 py-4">
        <div class="flex items-center justify-between gap-4">
          <div class="flex items-center gap-3">
            <div class="w-10 h-10 rounded-xl bg-gradient-to-br from-primary-500 to-primary-700 flex items-center justify-center shadow-lg shadow-primary-500/20">
              <ShieldCheckIcon class="w-6 h-6 text-white" />
            </div>
            <h1 class="text-xl md:text-2xl font-bold bg-clip-text text-transparent bg-gradient-to-r from-gray-100 to-gray-400">Krit Shimon</h1>
          </div>
          <div class="flex gap-2 md:gap-3">
            <NuxtLink to="/users" class="btn btn-secondary flex items-center gap-2 px-3 md:px-4">
              <UsersIcon class="w-5 h-5" />
              <span class="hidden md:inline">Users</span>
            </NuxtLink>
            <NuxtLink to="/logs" class="btn btn-secondary flex items-center gap-2 px-3 md:px-4">
              <ClipboardDocumentListIcon class="w-5 h-5" />
              <span class="hidden md:inline">Logs</span>
            </NuxtLink>
            <NuxtLink to="/kiosk" class="btn btn-primary flex items-center gap-2 px-3 md:px-4">
              <ComputerDesktopIcon class="w-5 h-5" />
              <span class="hidden md:inline">Kiosk Mode</span>
            </NuxtLink>
          </div>
        </div>
      </div>
    </header>

    <!-- Dashboard -->
    <main class="max-w-7xl mx-auto px-4 sm:px-6 lg:px-8 py-8 animate-fade-in">
      <div v-if="pending" class="flex flex-col items-center justify-center py-20">
        <div class="w-16 h-16 border-4 border-primary-500 border-t-transparent rounded-full animate-spin"></div>
        <p class="mt-4 text-gray-400 animate-pulse">Loading dashboard data...</p>
      </div>

      <div v-else-if="error" class="bg-red-500/10 border border-red-500/20 rounded-xl p-6 text-center">
        <div class="mx-auto w-12 h-12 bg-red-500/20 rounded-full flex items-center justify-center mb-3">
          <XCircleIcon class="w-8 h-8 text-red-500" />
        </div>
        <h3 class="text-red-400 font-semibold text-lg">Failed to load data</h3>
        <p class="text-red-400/80 mt-1">{{ error.message }}</p>
      </div>

      <div v-else-if="stats && stats.data" class="space-y-8">
        <!-- Stats Cards -->
        <div class="grid grid-cols-1 md:grid-cols-2 lg:grid-cols-4 gap-6">
          <div class="stat-card">
            <div class="flex items-center justify-between mb-4">
              <h3 class="text-gray-400 text-sm font-medium">Total Users</h3>
              <div class="w-10 h-10 rounded-lg bg-surface-800 flex items-center justify-center text-xl text-primary-400">
                <UsersIcon class="w-6 h-6" />
              </div>
            </div>
            <div class="flex items-end justify-between">
              <div>
                <p class="text-3xl font-bold text-white tracking-tight">
                  {{ usersData?.pagination?.total || 0 }}
                </p>
                <div class="flex items-center gap-2 mt-2">
                  <span class="w-2 h-2 rounded-full bg-green-500 animate-pulse"></span>
                  <p class="text-green-400 text-sm font-medium">{{ onlineUsersCount }} online</p>
                </div>
              </div>
            </div>
          </div>

          <div class="stat-card">
             <div class="flex items-center justify-between mb-4">
              <h3 class="text-gray-400 text-sm font-medium">Today Access</h3>
              <div class="w-10 h-10 rounded-lg bg-surface-800 flex items-center justify-center text-xl text-primary-400">
                <ChartBarIcon class="w-6 h-6" />
              </div>
            </div>
            <div class="flex items-end justify-between">
              <div>
                <p class="text-3xl font-bold text-white tracking-tight">
                  {{ stats.data?.access?.today || 0 }}
                </p>
                <p class="text-primary-400 text-sm mt-2 font-medium">{{ stats.data?.access?.week || 0 }} this week</p>
              </div>
            </div>
          </div>

          <div class="stat-card">
            <div class="flex items-center justify-between mb-4">
              <h3 class="text-gray-400 text-sm font-medium">Granted Today</h3>
              <div class="w-10 h-10 rounded-lg bg-green-500/10 flex items-center justify-center text-xl text-green-500">
                <CheckCircleIcon class="w-6 h-6" />
              </div>
            </div>
            <div class="flex items-end justify-between">
              <div>
                <p class="text-3xl font-bold text-white tracking-tight">
                  {{ stats.data?.access?.grantedToday || 0 }}
                </p>
                <p class="text-gray-500 text-sm mt-2">Successful entries</p>
              </div>
            </div>
          </div>

          <div class="stat-card">
            <div class="flex items-center justify-between mb-4">
              <h3 class="text-gray-400 text-sm font-medium">Denied Today</h3>
              <div class="w-10 h-10 rounded-lg bg-red-500/10 flex items-center justify-center text-xl text-red-500">
                <XCircleIcon class="w-6 h-6" />
              </div>
            </div>
            <div class="flex items-end justify-between">
              <div>
                <p class="text-3xl font-bold text-white tracking-tight">
                  {{ stats.data?.access?.deniedToday || 0 }}
                </p>
                <p class="text-gray-500 text-sm mt-2">Failed attempts</p>
              </div>
            </div>
          </div>
        </div>

        <!-- Chart -->
        <div class="glass-panel rounded-xl p-6">
          <div class="flex items-center justify-between mb-6">
            <h2 class="text-lg font-bold text-white flex items-center gap-2">
              <span class="w-1 h-6 bg-primary-500 rounded-full"></span>
              Access Trends
            </h2>
          </div>
          <div class="h-80 w-full">
            <canvas ref="chartCanvas"></canvas>
          </div>
        </div>

        <!-- Recent Logs -->
        <div class="glass-panel rounded-xl overflow-hidden">
          <div class="px-6 py-4 border-b border-surface-800/50 flex items-center justify-between">
            <h2 class="text-lg font-bold text-white flex items-center gap-2">
              <span class="w-1 h-6 bg-primary-500 rounded-full"></span>
              Recent Activity
            </h2>
            <NuxtLink to="/logs" class="text-sm text-primary-400 hover:text-primary-300 font-medium flex items-center gap-1">
              View All <ArrowRightIcon class="w-4 h-4" />
            </NuxtLink>
          </div>
          <div class="overflow-x-auto">
            <table class="modern-table">
              <thead>
                <tr>
                  <th>Time</th>
                  <th>User</th>
                  <th>Method</th>
                  <th>Status</th>
                  <th>Confidence</th>
                </tr>
              </thead>
              <tbody>
                <tr v-for="log in (stats.data?.recentLogs || [])" :key="log._id" class="group">
                  <td class="font-mono text-xs text-gray-400">
                    {{ formatTime(log.timestamp) }}
                  </td>
                  <td>
                    <div class="flex items-center gap-3">
                      <div class="w-8 h-8 rounded-full bg-surface-800 flex items-center justify-center text-xs font-bold text-gray-400 border border-surface-700">
                        {{ (log.userName || log.userId?.name || 'U').charAt(0).toUpperCase() }}
                      </div>
                      <span class="font-medium text-white group-hover:text-primary-400 transition-colors">
                        {{ log.userName || log.userId?.name || 'Unknown' }}
                      </span>
                    </div>
                  </td>
                  <td>
                    <div class="flex items-center gap-2">
                      <FingerPrintIcon class="w-5 h-5 text-gray-400" />
                      <span class="text-xs text-gray-400">FP ID: {{ log.fingerprintId }}</span>
                    </div>
                  </td>
                  <td>
                    <span v-if="log.status === 'granted'" class="badge badge-success">
                      Granted
                    </span>
                    <span v-else-if="log.status === 'denied'" class="badge badge-danger">
                      Denied
                    </span>
                    <span v-else class="badge badge-neutral">
                      Unknown
                    </span>
                  </td>
                  <td>
                    <div class="flex items-center gap-2">
                      <div class="w-16 h-1.5 bg-surface-800 rounded-full overflow-hidden">
                        <div class="h-full bg-primary-500 rounded-full" :style="{ width: `${log.confidence || 0}%` }"></div>
                      </div>
                      <span class="text-xs font-mono text-gray-400">{{ log.confidence || 0 }}%</span>
                    </div>
                  </td>
                </tr>
              </tbody>
            </table>
          </div>
        </div>
      </div>
    </main>
  </div>
</template>

<script setup lang="ts">
import { Chart, registerables } from 'chart.js'
import type { ChartConfiguration } from 'chart.js'
import { 
  ShieldCheckIcon, 
  UsersIcon, 
  ClipboardDocumentListIcon, 
  ComputerDesktopIcon, 
  ChartBarIcon,
  ArrowRightIcon,
  FingerPrintIcon
} from '@heroicons/vue/24/outline'
import { CheckCircleIcon, XCircleIcon } from '@heroicons/vue/24/solid'

Chart.register(...registerables)

const chartCanvas = ref<HTMLCanvasElement | null>(null)

// Computed property for online users count
const onlineUsersCount = computed(() => {
  if (!usersData.value?.users) return 0
  return usersData.value.users.filter((user: any) => user.isOnline).length
})

let chartInstance: Chart | null = null

// Fetch users count from API
const { data: usersData, refresh: refreshUsers } = await useFetch('/api/users?limit=1000', {
  key: 'dashboard-users'
})

// Fetch data directly from Google Sheets
const { data: stats, pending, error, refresh } = await useFetch('https://opensheet.elk.sh/1KDJblYZZv11UeJkzt-j05NeDuw34hq3XqfE5cqcOBpU/Record', {
  key: 'dashboard-stats',
  transform: (data: any[]) => {
    // console.log('📊 Fetching dashboard data from Google Sheets...')
    
    if (!Array.isArray(data)) {
      throw new Error('Invalid response from Google Sheets')
    }
    
    // Helper function to map Google Sheets status to web format
    const mapStatus = (status: string): string => {
      const statusLower = status.toLowerCase()
      if (statusLower === 'access' || statusLower === 'check-in' || statusLower === 'check-out') {
        return 'granted'
      } else if (statusLower === 'denied') {
        return 'denied'
      }
      return 'unknown'
    }
    
    // Create user lookup map from API data
    const userLookup = new Map()
    if (usersData.value?.users) {
      usersData.value.users.forEach((user: any) => {
        userLookup.set(user.fingerprintId, user.name)
      })
    }
    
    // Transform Google Sheets data
    const logs = data.map((row: any) => {
      const fpId = parseInt(row.FingerprintID) || parseInt(row.fingerprintId) || -1
      const sheetUserName = row.UserName || row.userName || row.name
      const apiUserName = userLookup.get(fpId)
      
      return {
        fingerprintId: fpId,
        status: mapStatus(row.Status || row.status || 'unknown'),
        confidence: parseInt(row.Confidence) || parseInt(row.confidence) || 0,
        timestamp: row.Timestamp || row.timestamp || new Date().toISOString(),
        userName: apiUserName || sheetUserName || 'Unknown'
      }
    })
    
    const now = new Date()
    const today = new Date(now.getFullYear(), now.getMonth(), now.getDate())
    const thisWeek = new Date(now.getTime() - 7 * 24 * 60 * 60 * 1000)
    
    // Calculate stats
    const todayLogs = logs.filter(log => new Date(log.timestamp) >= today).length
    const weekLogs = logs.filter(log => new Date(log.timestamp) >= thisWeek).length
    
    const grantedToday = logs.filter(log => {
      const logDate = new Date(log.timestamp)
      return logDate >= today && log.status === 'granted'
    }).length
    
    const deniedToday = logs.filter(log => {
      const logDate = new Date(log.timestamp)
      return logDate >= today && log.status === 'denied'
    }).length
    
    // Recent logs (last 10)
    const recentLogs = logs
      .sort((a, b) => new Date(b.timestamp).getTime() - new Date(a.timestamp).getTime())
      .slice(0, 10)
    
    // Daily stats for chart
    const dailyStats = []
    for (let i = 6; i >= 0; i--) {
      const date = new Date(now.getTime() - i * 24 * 60 * 60 * 1000)
      const startOfDay = new Date(date.getFullYear(), date.getMonth(), date.getDate())
      const endOfDay = new Date(startOfDay.getTime() + 24 * 60 * 60 * 1000)
      
      const dayLogs = logs.filter(log => {
        const logDate = new Date(log.timestamp)
        return logDate >= startOfDay && logDate < endOfDay
      })
      
      const granted = dayLogs.filter(log => log.status === 'granted').length
      const denied = dayLogs.filter(log => log.status === 'denied').length
      
      dailyStats.push({
        date: startOfDay.toLocaleDateString('en-US', { weekday: 'short' }),
        granted,
        denied,
        total: granted + denied
      })
    }
    
    return {
      success: true,
      data: {
        users: { total: 0, active: 0, inactive: 0 },
        access: { today: todayLogs, week: weekLogs, month: logs.length, grantedToday, deniedToday },
        recentLogs,
        dailyStats
      }
    }
  }
})

const createChart = () => {
  if (chartInstance) {
    chartInstance.destroy()
    chartInstance = null
  }
  
  // Ensure DOM is ready and data exists
  if (!chartCanvas.value || !stats.value?.data?.dailyStats) return

  const ctx = chartCanvas.value.getContext('2d')
  if (!ctx) return

  // Chart configuration
  const config: ChartConfiguration = {
    type: 'bar',
    data: {
      labels: stats.value.data.dailyStats.map((d: any) => d.date),
      datasets: [
        {
          label: 'Granted',
          data: stats.value.data.dailyStats.map((d: any) => d.granted),
          backgroundColor: '#8b5cf6', // primary-500
          borderRadius: 4,
          maxBarThickness: 32
        },
        {
          label: 'Denied',
          data: stats.value.data.dailyStats.map((d: any) => d.denied),
          backgroundColor: '#3f3f46', // surface-700
          borderRadius: 4,
          maxBarThickness: 32
        }
      ]
    },
    options: {
      responsive: true,
      maintainAspectRatio: false,
      plugins: {
        legend: {
          display: true,
          position: 'top',
          labels: { color: '#a1a1aa' } // surface-400
        },
        tooltip: {
          backgroundColor: '#18181b', // surface-900
          titleColor: '#fff',
          bodyColor: '#d4d4d8', // surface-300
          borderColor: '#3f3f46',
          borderWidth: 1,
          padding: 12
        }
      },
      scales: {
        y: {
          beginAtZero: true,
          grid: { color: '#27272a' }, // surface-800
          ticks: { color: '#71717a' } // surface-500
        },
        x: {
          grid: { display: false },
          ticks: { color: '#a1a1aa' } // surface-400
        }
      }
    }
  }
  
  chartInstance = new Chart(ctx, config)
}

// Watch for chart canvas availability (handles v-if toggles)
watch(chartCanvas, (newCanvas) => {
  if (newCanvas && stats.value?.data?.dailyStats) {
    createChart()
  }
})

// Watch for stats changes to update chart
watch(() => stats.value?.data?.dailyStats, (newStats) => {
  if (newStats && chartCanvas.value) {
    createChart()
  }
}, { deep: true })

// Formatter function
const formatTime = (timestamp: string) => {
  const date = new Date(timestamp)
  return date.toLocaleString('th-TH', {
    day: '2-digit', month: '2-digit', year: 'numeric',
    hour: '2-digit', minute: '2-digit'
  })
}

let refreshInterval: NodeJS.Timeout | null = null

onMounted(() => {
  // Chart is handled by watchers now, but we keep this check for immediate availability
  if (chartCanvas.value && stats.value?.data?.dailyStats) {
    createChart()
  }

  // Auto refresh every 30 seconds
  refreshInterval = setInterval(() => { 
    refreshUsers()
    refresh()
  }, 30000)
})

onUnmounted(() => {
  if (chartInstance) chartInstance.destroy()
  if (refreshInterval) clearInterval(refreshInterval)
})
</script>
