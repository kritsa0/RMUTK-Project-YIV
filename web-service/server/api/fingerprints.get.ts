import User from '~/server/models/User'

export default defineEventHandler(async (event) => {
  try {
    const query = getQuery(event)
    const isActive = query.active !== 'false' // Default to active only
    
    // Build filter
    const filter: any = {}
    if (isActive) {
      filter.isActive = true
    }
    
    // Get users with fingerprint data
    const users = await User.find(filter)
      .select('fingerprintId name isActive enrolledAt lastAccess template')
      .sort({ enrolledAt: -1 })
    
    console.log(`📋 Retrieved ${users.length} users with fingerprints`)
    
    return {
      success: true,
      fingerprints: users, // Keep same response format for compatibility
      count: users.length
    }
    
  } catch (error) {
    console.error('❌ Error fetching users:', error)
    return {
      success: false,
      error: 'Failed to fetch users'
    }
  }
})