import User from '~/server/models/User'

export default defineEventHandler(async (event) => {
  try {
    // Get query parameters
    const query = getQuery(event)
    const limit = parseInt(query.limit as string) || 100
    const skip = parseInt(query.skip as string) || 0
    
    // Build filter (no status filter needed)
    const filter: any = {}
    
    // Get users from database
    const users = await User.find(filter)
      .select('fingerprintId name isOnline enrolledAt lastAccess')
      .sort({ enrolledAt: -1 })
      .limit(limit)
      .skip(skip)
    
    // Get total count
    const total = await User.countDocuments(filter)
    
    console.log(`📋 Retrieved ${users.length} users from database`)
    
    return {
      success: true,
      users: users,
      pagination: {
        total,
        limit,
        skip,
        hasMore: skip + users.length < total
      }
    }
    
  } catch (error) {
    console.error('❌ Error fetching users:', error)
    return {
      success: false,
      error: 'Failed to fetch users'
    }
  }
})