<template>
  <div class="relative z-10">
    <!-- Header -->
    <header class="glass-header">
      <div class="max-w-7xl mx-auto px-4 sm:px-6 lg:px-8 py-4">
        <div>
          <NuxtLink to="/" class="text-primary-400 hover:text-primary-300 text-sm mb-2 inline-flex items-center gap-1 transition-colors">
            <ArrowLeftIcon class="w-4 h-4" /> <span class="hidden sm:inline">Back to Dashboard</span> <span class="sm:hidden">Back</span>
          </NuxtLink>
           <h1 class="text-xl md:text-2xl font-bold text-white flex items-center gap-2">
            <ClipboardDocumentListIcon class="w-6 h-6 md:w-8 md:h-8 text-primary-500" />
             Access Logs
          </h1>
        </div>
      </div>
    </header>

    <main class="max-w-7xl mx-auto px-4 sm:px-6 lg:px-8 py-8 animate-fade-in">
      <!-- Filters -->
      <div class="glass-panel rounded-xl p-5 mb-6">
        <div class="grid grid-cols-1 md:grid-cols-3 gap-5">
          <div>
            <label class="block text-sm font-medium text-gray-300 mb-1.5">Status</label>
            <select v-model="filterStatus">
              <option value="">All Statuses</option>
              <option value="granted">Granted</option>
              <option value="denied">Denied</option>
              <option value="unknown">Unknown</option>
            </select>
          </div>
          <div>
            <label class="block text-sm font-medium text-gray-300 mb-1.5">Fingerprint ID</label>
            <input
              v-model="filterFingerprintId"
              type="number"
              placeholder="Search by ID..."
            />
          </div>
          <div class="flex items-end">
            <button @click="applyFilters" class="btn btn-primary w-full flex items-center justify-center gap-2">
              <MagnifyingGlassIcon class="w-5 h-5" />
              Apply Filters
            </button>
          </div>
        </div>
      </div>

      <!-- Logs Table -->
      <div class="glass-panel rounded-xl overflow-hidden">
        <div v-if="pending" class="flex flex-col items-center justify-center py-12">
           <div class="w-10 h-10 border-2 border-primary-500 border-t-transparent rounded-full animate-spin"></div>
        </div>

        <div v-else-if="error" class="p-6 text-red-400 text-center flex flex-col items-center gap-3">
          <XCircleIcon class="w-12 h-12" />
          <p>Error: {{ error.message }}</p>
        </div>

        <div v-else>
          <div class="overflow-x-auto">
            <table class="modern-table">
              <thead>
                <tr>
                  <th>Timestamp</th>
                  <th>User</th>
                  <th>FP ID</th>
                  <th>Status</th>
                  <th>Confidence</th>
                  <th>Device</th>
                </tr>
              </thead>
              <tbody>
                <tr v-for="log in logs?.data" :key="log._id" class="group">
                  <td class="text-gray-400 font-mono text-xs">
                    {{ formatTime(log.timestamp) }}
                  </td>
                  <td class="font-medium text-white group-hover:text-primary-400 transition-colors">
                    {{ log.userId?.name || 'Unknown' }}
                  </td>
                  <td class="font-mono text-gray-400">
                    #{{ log.fingerprintId }}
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
                    <div class="w-16 h-1.5 bg-surface-800 rounded-full overflow-hidden">
                       <div class="h-full bg-primary-500 rounded-full" :style="{ width: `${log.confidence || 0}%` }"></div>
                    </div>
                  </td>
                  <td class="text-gray-400 text-xs text-center">
                    <div class="flex items-center gap-1">
                      <CpuChipIcon class="w-4 h-4 text-gray-500" />
                      {{ log.deviceId || '-' }}
                    </div>
                  </td>
                </tr>
              </tbody>
            </table>
          </div>

          <!-- Pagination -->
          <div v-if="logs?.pagination" class="px-6 py-4 border-t border-surface-800/50 flex items-center justify-between bg-surface-900/40">
            <div class="text-sm text-gray-400">
              Showing {{ (logs.pagination.page - 1) * logs.pagination.limit + 1 }} to 
              {{ Math.min(logs.pagination.page * logs.pagination.limit, logs.pagination.total) }} of 
              {{ logs.pagination.total }} results
            </div>
            <div class="flex gap-2">
              <button
                @click="changePage(logs.pagination.page - 1)"
                :disabled="logs.pagination.page === 1"
                class="btn btn-secondary px-3 py-1.5 text-xs disabled:opacity-50 disabled:cursor-not-allowed flex items-center gap-1"
              >
                <ChevronLeftIcon class="w-3 h-3" />
                Previous
              </button>
              <button
                @click="changePage(logs.pagination.page + 1)"
                :disabled="logs.pagination.page >= logs.pagination.pages"
                class="btn btn-secondary px-3 py-1.5 text-xs disabled:opacity-50 disabled:cursor-not-allowed flex items-center gap-1"
              >
                Next
                <ChevronRightIcon class="w-3 h-3" />
              </button>
            </div>
          </div>
        </div>
      </div>
    </main>
  </div>
</template>

<script setup lang="ts">
import { 
  ClipboardDocumentListIcon, 
  ArrowLeftIcon, 
  MagnifyingGlassIcon, 
  CpuChipIcon, 
  ChevronLeftIcon,
  ChevronRightIcon,
  XCircleIcon 
} from '@heroicons/vue/24/outline'

const currentPage = ref(1)
const filterStatus = ref('')
const filterFingerprintId = ref('')
const appliedFilters = ref({
  status: '',
  fingerprintId: ''
})

// Fetch data directly from Google Sheets
const { data: logs, pending, error, refresh } = await useFetch('https://opensheet.elk.sh/1KDJblYZZv11UeJkzt-j05NeDuw34hq3XqfE5cqcOBpU/Record', {
  key: 'logs-data',
  transform: (data: any[]) => {
    console.log('📊 Fetching logs from Google Sheets...')
    console.log('✅ Google Sheets response received, rows:', data.length)
    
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
    
    // Transform Google Sheets data to match our format
    let transformedLogs = data.map((row: any, index: number) => ({
      _id: `gs_${Date.now()}_${index}`, // Generate fake ID
      fingerprintId: parseInt(row.FingerprintID) || parseInt(row.fingerprintId) || -1,
      userId: { name: row.UserName || row.userName || row.name || 'Unknown' },
      status: mapStatus(row.Status || row.status || 'unknown'),
      confidence: parseInt(row.Confidence) || parseInt(row.confidence) || 0,
      deviceId: row.Device || row.device || 'ESP32-Core',
      timestamp: row.Timestamp || row.timestamp || new Date().toISOString(),
      createdAt: row.Timestamp || row.timestamp || new Date().toISOString(),
      updatedAt: row.Timestamp || row.timestamp || new Date().toISOString(),
      userName: row.UserName || row.userName || row.name || 'Unknown'
    }))
    
    // Apply filters
    if (appliedFilters.value.status) {
      transformedLogs = transformedLogs.filter((log: any) => log.status === appliedFilters.value.status)
    }
    if (appliedFilters.value.fingerprintId) {
      transformedLogs = transformedLogs.filter((log: any) => log.fingerprintId === parseInt(appliedFilters.value.fingerprintId))
    }
    
    // Sort by timestamp (newest first)
    transformedLogs.sort((a: any, b: any) => new Date(b.timestamp).getTime() - new Date(a.timestamp).getTime())
    
    // Apply pagination
    const page = currentPage.value
    const limit = 20
    const total = transformedLogs.length
    const startIndex = (page - 1) * limit
    const paginatedLogs = transformedLogs.slice(startIndex, startIndex + limit)
    
    return {
      success: true,
      data: paginatedLogs,
      pagination: {
        page,
        limit,
        total,
        pages: Math.ceil(total / limit)
      }
    }
  },
  watch: [currentPage, appliedFilters]
})

const formatTime = (timestamp: string) => {
  const date = new Date(timestamp)
  return date.toLocaleString('th-TH', {
    day: '2-digit',
    month: '2-digit',
    year: 'numeric',
    hour: '2-digit',
    minute: '2-digit',
    second: '2-digit'
  })
}

const applyFilters = () => {
  appliedFilters.value = {
    status: filterStatus.value,
    fingerprintId: filterFingerprintId.value
  }
  currentPage.value = 1
}

const changePage = (page: number) => {
  currentPage.value = page
}

// Auto refresh every 10 seconds
let refreshInterval: NodeJS.Timeout | null = null

onMounted(() => {
  refreshInterval = setInterval(() => {
    refresh()
  }, 10000)
})

onUnmounted(() => {
  if (refreshInterval) {
    clearInterval(refreshInterval)
  }
})
</script>
