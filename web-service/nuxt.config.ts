// https://nuxt.com/docs/api/configuration/nuxt-config
export default defineNuxtConfig({
  app: {
    head: {
      link: [
        { rel: 'preconnect', href: 'https://fonts.googleapis.com' },
        { rel: 'preconnect', href: 'https://fonts.gstatic.com', crossorigin: '' },
        { rel: 'stylesheet', href: 'https://fonts.googleapis.com/css2?family=Inter:wght@300;400;500;600;700&display=swap' }
      ]
    }
  },
  compatibilityDate: '2024-11-01',
  devtools: { enabled: false }, // Disable in production

  modules: [
    '@nuxtjs/tailwindcss'
  ],

  runtimeConfig: {
    // Environment variables are automatically mapped to runtime config
    // MONGODB_URI env var will be available as runtimeConfig.mongodbUri
    mongodbUri: '', // Will be overridden by MONGODB_URI env var
    public: {
      apiBase: '/api' // Will be overridden by NUXT_PUBLIC_API_BASE env var
    }
  },

  nitro: {
    plugins: ['~/server/plugins/mongodb.ts'],
    preset: 'node-server',
    experimental: {
      wasm: false
    }
  },

  // Production optimizations
  ssr: true,

  // Build configuration
  build: {
    transpile: []
  },

  // Vite configuration for better compatibility
  vite: {
    define: {
      'import.meta.vitest': 'undefined'
    }
  },

  // CSS configuration
  css: ['~/assets/css/main.css'],

  // PostCSS configuration
  postcss: {
    plugins: {
      tailwindcss: {},
      autoprefixer: {}
    }
  }
})
