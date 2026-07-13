<template>
  <div class="relative z-10">
    <!-- Header -->
    <header class="glass-header">
      <div class="max-w-7xl mx-auto px-4 sm:px-6 lg:px-8 py-4">
        <div class="flex items-center justify-between gap-4">
          <div>
            <NuxtLink to="/" class="text-primary-400 hover:text-primary-300 text-sm mb-2 inline-flex items-center gap-1 transition-colors">
              <ArrowLeftIcon class="w-4 h-4" /> <span class="hidden sm:inline">Back to Dashboard</span> <span class="sm:hidden">Back</span>
            </NuxtLink>
            <h1 class="text-xl md:text-2xl font-bold text-white flex items-center gap-2">
              <UsersIcon class="w-6 h-6 md:w-8 md:h-8 text-primary-500" />
              User Management
            </h1>
          </div>
          <button @click="logout" class="btn btn-secondary text-red-400 hover:text-red-300 hover:bg-red-500/10 border-red-500/20 flex items-center gap-2 px-3 md:px-4">
            <ArrowRightOnRectangleIcon class="w-5 h-5" />
            <span class="hidden md:inline">Logout</span>
          </button>
        </div>
      </div>
    </header>

    <main class="max-w-7xl mx-auto px-4 sm:px-6 lg:px-8 py-8 animate-fade-in">
      <!-- Search -->
      <div class="mb-6">
        <div class="relative">
          <div class="absolute inset-y-0 left-0 pl-3 flex items-center pointer-events-none">
            <MagnifyingGlassIcon class="w-5 h-5 text-gray-500" />
          </div>
          <input
            v-model="searchQuery"
            type="text"
            placeholder="Search by name or email..."
            class="pl-10"
            @input="debouncedSearch"
          />
        </div>
      </div>

      <!-- Users Table -->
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
                  <th>User ID</th>
                  <th>Name</th>
                  <th>Status</th>
                  <th>Fingerprints</th>
                  <th>Last Access</th>
                  <th>Actions</th>
                </tr>
              </thead>
              <tbody>
                <tr v-for="user in filteredUsers" :key="user.userId" class="group">
                  <td class="font-mono text-gray-400">
                    <div class="flex items-center gap-2">
                         <div class="w-8 h-8 rounded-lg bg-indigo-500/10 flex items-center justify-center text-indigo-400 font-bold border border-indigo-500/20">
                           {{ user.userId }}
                         </div>
                    </div>
                  </td>
                  <td class="font-medium text-white group-hover:text-primary-400 transition-colors">
                    {{ user.name }}
                    <div class="text-xs text-gray-500">Enrolled {{ formatTime(user.enrolledAt) }}</div>
                  </td>
                  <td>
                    <span v-if="user.isOnline" class="badge badge-success flex items-center gap-1.5 px-2">
                      <span class="w-1.5 h-1.5 bg-green-400 rounded-full animate-pulse"></span>
                      Online
                    </span>
                     <span v-else class="badge badge-neutral flex items-center gap-1.5 px-2">
                      <span class="w-1.5 h-1.5 bg-gray-400 rounded-full"></span>
                      Offline
                    </span>
                  </td>
                  <td class="text-gray-400 text-sm">
                    <span class="text-white font-mono font-bold">{{ user.fingerprintCount }}</span> fingers
                    <span class="text-xs text-gray-600 ml-1">#{{ user.fingerprints.join(', #') }}</span>
                  </td>
                  <td class="text-gray-400">
                    {{ user.lastAccess ? formatTime(user.lastAccess) : 'Never' }}
                  </td>
                  <td>
                    <div class="flex items-center gap-3">
                      <button @click="editUser(user)" class="text-primary-400 hover:text-primary-300 text-sm font-medium transition-colors flex items-center gap-1">
                        <PencilIcon class="w-4 h-4" />
                        Edit
                      </button>
                      <button @click="deleteUser(user)" class="text-red-400 hover:text-red-300 text-sm font-medium transition-colors flex items-center gap-1">
                        <TrashIcon class="w-4 h-4" />
                        Delete
                      </button>
                    </div>
                  </td>
                </tr>
              </tbody>
            </table>
          </div>

          <!-- Pagination -->
          <div v-if="users?.pagination" class="px-6 py-4 border-t border-surface-800/50 flex items-center justify-between bg-surface-900/40">
            <div class="text-sm text-gray-400">
              Showing {{ users.pagination.skip + 1 }} to 
              {{ Math.min(users.pagination.skip + users.users.length, users.pagination.total) }} of 
              {{ users.pagination.total }} results
            </div>
            <div class="flex gap-2">
              <button
                @click="changePage(currentPage - 1)"
                :disabled="currentPage === 1"
                class="btn btn-secondary px-3 py-1.5 text-xs disabled:opacity-50 disabled:cursor-not-allowed flex items-center gap-1"
              >
                <ChevronLeftIcon class="w-3 h-3" />
                Previous
              </button>
              <button
                @click="changePage(currentPage + 1)"
                :disabled="!users.pagination.hasMore"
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

    <!-- Edit Modal -->
    <div v-if="showEditModal" class="fixed inset-0 z-50 flex items-center justify-center p-4 bg-black/80 backdrop-blur-sm animate-fade-in">
      <div class="glass-panel w-full max-w-md p-0 overflow-hidden shadow-2xl ring-1 ring-white/10 animate-slide-up">
        <div class="p-6 border-b border-surface-700/50">
          <h2 class="text-xl font-bold text-white flex items-center gap-2">
            <PencilSquareIcon class="w-6 h-6 text-primary-500" />
            Edit User
          </h2>
          <p class="text-sm text-gray-400 mt-1">Update user information</p>
        </div>
        <form @submit.prevent="saveUser" class="p-6 space-y-4">
          <div>
            <label class="block text-sm font-medium text-gray-300 mb-1">
              Fingerprint ID
            </label>
            <input
              v-model.number="formData.fingerprintId"
              type="number"
              readonly
              disabled
              class="opacity-50 cursor-not-allowed"
            />
          </div>
          <div>
            <label class="block text-sm font-medium text-gray-300 mb-1">Name <span class="text-red-400">*</span></label>
            <input
              v-model="formData.name"
              type="text"
              required
              placeholder="Enter user name"
            />
          </div>
          <div class="pt-4 flex gap-3">
            <button type="button" @click="closeModal" class="flex-1 btn btn-secondary">
              Cancel
            </button>
            <button type="submit" class="flex-1 btn btn-primary">
              Save Changes
            </button>
          </div>
        </form>
      </div>
    </div>
  </div>
</template>

<script setup lang="ts">
import { 
  UsersIcon, 
  ArrowLeftIcon, 
  ArrowRightOnRectangleIcon, 
  MagnifyingGlassIcon, 
  PencilIcon, 
  TrashIcon, 
  ChevronLeftIcon, 
  ChevronRightIcon,
  PencilSquareIcon,
  XCircleIcon 
} from '@heroicons/vue/24/outline'

// Check authentication on mount instead of middleware
onMounted(() => {
  const authToken = useCookie('auth-token')
  if (!authToken.value) {
    navigateTo('/login')
  }
})

const searchQuery = ref('')
const currentPage = ref(1)

// Manual logout function (if needed)
const logout = () => {
  const authToken = useCookie('auth-token')
  authToken.value = null
  navigateTo('/login')
}
const showEditModal = ref(false)
const editingUser = ref<any>(null)
const formData = ref({
  fingerprintId: 1,
  name: ''
})

interface User {
  _id: string;
  fingerprintId: number;
  name: string;
  isOnline: boolean;
  enrolledAt?: string;
  lastAccess?: string;
}

const { data: users, pending, error, refresh } = await useFetch<{ success: boolean; users: User[] }>('/api/users', {
  query: {
    limit: 20,
    skip: computed(() => (currentPage.value - 1) * 20)
  },
  watch: [currentPage]
})

// Auto-refresh every 3 seconds
let refreshInterval: any = null

onMounted(() => {
  refreshInterval = setInterval(() => {
    refresh()
  }, 3000)
})

onUnmounted(() => {
  if (refreshInterval) {
    clearInterval(refreshInterval)
  }
})

const formatTime = (timestamp: string) => {
  const date = new Date(timestamp)
  return date.toLocaleString('th-TH', {
    day: '2-digit',
    month: '2-digit',
    hour: '2-digit',
    minute: '2-digit'
  })
}

let searchTimeout: any = null
const debouncedSearch = () => {
  clearTimeout(searchTimeout)
  searchTimeout = setTimeout(() => {
    currentPage.value = 1
  }, 500)
}

const groupedUsers = computed(() => {
  if (!users.value?.users) return []
  
  const groups = new Map<number, any>()
  
  users.value.users.forEach(user => {
    const userId = Math.floor(user.fingerprintId / 10)
    
    if (!groups.has(userId)) {
      groups.set(userId, {
        ...user,
        userId: userId,
        fingerprintCount: 1,
        fingerprints: [user.fingerprintId],
        ids: [user._id]
      })
    } else {
      const group = groups.get(userId)
      group.fingerprintCount++
      group.fingerprints.push(user.fingerprintId)
      group.ids.push(user._id)
      
      if (user.isOnline) group.isOnline = true
      if (user.lastAccess && (!group.lastAccess || new Date(user.lastAccess) > new Date(group.lastAccess))) {
        group.lastAccess = user.lastAccess
      }
    }
  })
  
  return Array.from(groups.values()).sort((a, b) => a.userId - b.userId)
})

const filteredUsers = computed(() => {
  if (!searchQuery.value) return groupedUsers.value
  const query = searchQuery.value.toLowerCase()
  return groupedUsers.value.filter(user => 
    user.name.toLowerCase().includes(query) || 
    user.userId.toString().includes(query)
  )
})

const changePage = (page: number) => {
  currentPage.value = page
}

const editUser = (user: any) => {
  editingUser.value = user
  formData.value = { ...user }
  showEditModal.value = true
}

// Enrollment via Remote Control only - no web scanning



const closeModal = () => {
  showEditModal.value = false
  editingUser.value = null
  formData.value = {
    fingerprintId: 1,
    name: ''
  }
}

const saveUser = async () => {
  try {
    // เฉพาะการแก้ไข - ส่งเฉพาะ name (ไม่ส่ง fingerprintId)
    await $fetch(`/api/users/${editingUser.value._id}`, {
      method: 'PUT',
      body: {
        name: formData.value.name
      }
    })
    closeModal()
    refresh()
  } catch (err: any) {
    alert('Error: ' + err.message)
  }
}

// No fingerprint enrollment via web - use Remote Control only

const deleteUser = async (user: any) => {
  if (!confirm(`Are you sure you want to delete User ${user.userId} (${user.name}) and all ${user.fingerprintCount} fingerprints?`)) return
  
  try {
    // Delete all fingerprints for this user
    await Promise.all(user.ids.map((id: string) => 
      $fetch(`/api/users/${id}`, { method: 'DELETE' })
    ))
    refresh()
  } catch (err: any) {
    alert('Error deleting user: ' + err.message)
  }
}
</script>
