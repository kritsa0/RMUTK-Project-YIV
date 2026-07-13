<template>
  <div class="modern-bg flex items-center justify-center min-h-screen px-4">
    <div class="flex items-center justify-center w-full max-w-md relative z-10">
      <div class="w-full space-y-8">
        <div class="text-center">
          <NuxtLink to="/" class="text-gray-400 hover:text-white text-sm mb-6 inline-block transition-colors">← Back to Home</NuxtLink>
          <div class="text-center mb-8 animate-slide-up">
            <div class="mb-6 inline-flex items-center justify-center w-16 h-16 rounded-2xl bg-gradient-to-br from-primary-500 to-primary-700 shadow-lg shadow-primary-500/20">
              <ShieldCheckIcon class="w-8 h-8 text-white" />
            </div>
            <h1 class="text-3xl font-bold text-white mb-2 tracking-tight">System Login</h1>
          </div>
        </div>
        
        <div class="glass-panel rounded-2xl p-8 shadow-2xl ring-1 ring-white/10">
          <form @submit.prevent="handleLogin" class="space-y-6">
            <div>
              <label for="username" class="block text-sm font-medium text-gray-300 mb-1.5">
                Username
              </label>
              <input
                id="username"
                v-model="form.username"
                type="text"
                required
                placeholder="Enter username"
              />
            </div>
            
            <div>
              <label for="password" class="block text-sm font-medium text-gray-300 mb-1.5">
                Password
              </label>
              <input
                id="password"
                v-model="form.password"
                type="password"
                required
                placeholder="Enter password"
              />
            </div>
            
            <div v-if="error" class="bg-red-500/10 border border-red-500/20 text-red-400 px-4 py-3 rounded-lg text-sm">
              {{ error }}
            </div>
            
            <button
              type="submit"
              :disabled="loading"
              class="btn btn-primary w-full py-3 flex items-center justify-center font-bold"
            >
              <span v-if="loading" class="mr-2 animate-spin">⚪</span>
              {{ loading ? 'Authenticating...' : 'Sign In' }}
            </button>
          </form>
        </div>
        
        <div class="text-center text-gray-500 text-xs">
          <p>Restricted Area. Authorized Personnel Only.</p>
        </div>
      </div>
    </div>
  </div>
</template>

<script setup lang="ts">
import { ShieldCheckIcon } from '@heroicons/vue/24/outline'

definePageMeta({
  layout: false,
  middleware: []
})

const form = ref({
  username: '',
  password: ''
})

const loading = ref(false)
const error = ref('')

const handleLogin = async () => {
  loading.value = true
  error.value = ''
  
  try {
    // Simple authentication check
    if (form.value.username === 'rmutk' && form.value.password === '1') {
      // Set auth cookie
      const authToken = useCookie('auth-token', {
        maxAge: 60 * 60 * 24 * 7 // 7 days
      })
      
      authToken.value = 'authenticated'
      
      // Redirect to dashboard
      await navigateTo('/')
    } else {
      error.value = 'Invalid username or password'
    }
  } catch (err) {
    error.value = 'Login failed. Please try again.'
  } finally {
    loading.value = false
  }
}

// Check if already authenticated
onMounted(() => {
  const authToken = useCookie('auth-token')
  if (authToken.value) {
    navigateTo('/')
  }
})
</script>