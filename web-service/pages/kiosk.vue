<template>
  <div class="modern-bg text-white">
    <!-- Header -->
    <header class="glass-header !bg-primary-950/20 !backdrop-blur-none border-none">
      <div class="max-w-7xl mx-auto px-8 py-6">
        <div class="flex items-center justify-between">
          <div class="text-gray-400 font-mono text-sm">
            LAST UPDATE: <span class="text-primary-400">{{ lastUpdate }}</span>
          </div>
          <div class="flex items-center gap-4">
             <div class="px-3 py-1 rounded-full bg-red-500/20 text-red-400 text-xs font-bold animate-pulse flex items-center gap-2">
                <span class="w-2 h-2 rounded-full bg-red-500 animate-ping"></span>
                LIVE
             </div>
          </div>
          <div class="text-right">
            <div class="text-3xl font-mono font-bold tracking-wider text-white">{{ currentTime }}</div>
            <div class="text-gray-400 text-sm uppercase">{{ currentDate }}</div>
          </div>
        </div>
      </div>
    </header>

    <!-- Main Content -->
    <main class="max-w-7xl mx-auto px-8 py-12">

      <!-- Online Users -->
      <div class="glass-panel rounded-3xl p-10 border-surface-700/30">
        <div class="flex items-center justify-between mb-10">
        </div>

        <div v-if="loading" class="flex flex-col items-center justify-center py-20">
           <div class="w-20 h-20 border-4 border-primary-500 border-t-transparent rounded-full animate-spin mb-6"></div>
           <p class="text-xl text-gray-300 animate-pulse">Scanning system...</p>
        </div>

        <div v-else-if="error" class="text-center py-20 flex flex-col items-center gap-4">
          <ExclamationTriangleIcon class="w-16 h-16 text-yellow-500" />
          <p class="text-xl text-red-400">Connection Error: {{ error }}</p>
        </div>

        <div v-else-if="onlineUsers.length === 0" class="text-center py-24 flex flex-col items-center gap-6">
          <BuildingOffice2Icon class="w-32 h-32 text-surface-700" />
          <p class="text-2xl text-gray-400 font-light">No active users on site</p>
        </div>

        <div v-else class="grid grid-cols-1 md:grid-cols-2 lg:grid-cols-3 xl:grid-cols-4 gap-6">
          <div 
            v-for="user in onlineUsers" 
            :key="user._id"
            class="bg-surface-800/40 backdrop-blur-md rounded-2xl p-6 text-center border border-surface-700 hover:border-primary-500/50 transition-all duration-300 group"
          >
            <div class="w-20 h-20 mx-auto bg-surface-700 rounded-full flex items-center justify-center text-4xl mb-4 shadow-lg group-hover:scale-110 transition-transform duration-300 overflow-hidden">
                <UserIcon class="w-10 h-10 text-gray-400 group-hover:text-primary-400 transition-colors" />
            </div>
            <h3 class="text-xl font-bold mb-2 text-white">{{ user.name }}</h3>
            <div class="flex items-center justify-center gap-2 text-green-400 bg-green-500/10 py-1.5 px-4 rounded-full mx-auto w-max mb-4">
              <div class="w-2 h-2 bg-green-400 rounded-full animate-pulse"></div>
              <span class="text-xs font-bold uppercase tracking-wider">Online</span>
            </div>
            <div v-if="user.lastAccess" class="text-xs text-gray-500 mt-2 font-mono flex items-center justify-center gap-1">
              <ClockIcon class="w-3 h-3" />
              {{ formatTime(user.lastAccess) }}
            </div>
          </div>
        </div>
      </div>

    </main>
  </div>
</template>

<script setup lang="ts">
import { 
  UserIcon, 
  BuildingOffice2Icon, 
  ExclamationTriangleIcon, 
  ClockIcon 
} from '@heroicons/vue/24/outline'

// Set page layout to none for fullscreen kiosk mode
definePageMeta({
  layout: false
})

// Reactive data
const onlineUsers = ref([])
const recentLogs = ref([])
const todayAccess = ref({ granted: 0, denied: 0 })
const loading = ref(true)
const error = ref('')
const currentTime = ref('')
const currentDate = ref('')
const lastUpdate = ref('')

// Format time function
const formatTime = (timestamp: string) => {
  const date = new Date(timestamp)
  return date.toLocaleString('th-TH', {
    day: '2-digit',
    month: '2-digit',
    hour: '2-digit',
    minute: '2-digit'
  })
}

// Update clock
const updateClock = () => {
  const now = new Date()
  currentTime.value = now.toLocaleTimeString('th-TH', {
    hour: '2-digit',
    minute: '2-digit',
    second: '2-digit'
  })
  currentDate.value = now.toLocaleDateString('th-TH', {
    weekday: 'long',
    year: 'numeric',
    month: 'long',
    day: 'numeric'
  })
}

// Fetch online users
const fetchOnlineUsers = async () => {
  try {
    const response = await $fetch('/api/users?limit=100')
    if (response.success && response.users) {
      onlineUsers.value = response.users.filter((user: any) => user.isOnline)
      lastUpdate.value = new Date().toLocaleTimeString('th-TH')
    }
  } catch (err: any) {
    console.error('Error fetching users:', err)
    error.value = err.message
  }
}

// Fetch recent logs from Google Sheets
const fetchRecentLogs = async () => {
  try {
    const response = await $fetch('https://opensheet.elk.sh/1KDJblYZZv11UeJkzt-j05NeDuw34hq3XqfE5cqcOBpU/Record')
    
    if (Array.isArray(response)) {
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
      
      // Transform Google Sheets data
      const logs = response.map((row: any) => ({
        fingerprintId: parseInt(row.FingerprintID) || parseInt(row.fingerprintId) || -1,
        status: mapStatus(row.Status || row.status || 'unknown'),
        confidence: parseInt(row.Confidence) || parseInt(row.confidence) || 0,
        timestamp: row.Timestamp || row.timestamp || new Date().toISOString(),
        userName: row.UserName || row.userName || row.name || 'Unknown'
      }))
      
      // Sort by timestamp (newest first)
      recentLogs.value = logs
        .sort((a, b) => new Date(b.timestamp).getTime() - new Date(a.timestamp).getTime())
        .slice(0, 10)
      
      // Calculate today's stats
      const today = new Date()
      const startOfDay = new Date(today.getFullYear(), today.getMonth(), today.getDate())
      
      const todayLogs = logs.filter(log => {
        const logDate = new Date(log.timestamp)
        return logDate >= startOfDay
      })
      
      todayAccess.value = {
        granted: todayLogs.filter(log => log.status === 'granted').length,
        denied: todayLogs.filter(log => log.status === 'denied').length
      }
    }
  } catch (err: any) {
    console.error('Error fetching logs:', err)
  }
}

// Initial load
const loadData = async () => {
  loading.value = true
  error.value = ''
  
  try {
    await Promise.all([
      fetchOnlineUsers(),
      fetchRecentLogs()
    ])
  } catch (err: any) {
    error.value = err.message
  } finally {
    loading.value = false
  }
}

// Auto refresh intervals
let clockInterval: NodeJS.Timeout
let dataInterval: NodeJS.Timeout

onMounted(() => {
  // Initial load
  updateClock()
  loadData()
  
  // Update clock every second
  clockInterval = setInterval(updateClock, 1000)
  
  // Update data every 10 seconds
  dataInterval = setInterval(loadData, 10000)
})

onUnmounted(() => {
  if (clockInterval) clearInterval(clockInterval)
  if (dataInterval) clearInterval(dataInterval)
})

// SEO
useHead({
  title: 'Kiosk Mode - Fingerprint System',
  meta: [
    { name: 'description', content: 'Kiosk display showing online users and recent activity' }
  ]
})
</script>

<style scoped>
/* Custom animations */
@keyframes pulse {
  0%, 100% {
    opacity: 1;
  }
  50% {
    opacity: 0.5;
  }
}

.animate-pulse {
  animation: pulse 2s cubic-bezier(0.4, 0, 0.6, 1) infinite;
}

/* Fullscreen styles */
body {
  overflow-x: hidden;
}

/* Smooth transitions */
* {
  transition: all 0.3s ease;
}
</style>