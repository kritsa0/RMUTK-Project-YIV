export default defineNuxtRouteMiddleware((to, from) => {
  // Only protect /users page
  if (to.path !== '/users') {
    return
  }

  // Only run on client side and on initial page load
  if (process.client) {
    // Check if user is authenticated for /users page
    const isAuthenticated = useCookie('auth-token', {
      default: () => null,
      maxAge: 60 * 60 * 24 * 7 // 7 days
    })

    if (!isAuthenticated.value) {
      return navigateTo('/login')
    }
  }
})