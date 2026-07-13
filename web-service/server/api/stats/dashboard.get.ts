import User from '~/server/models/User'

export default defineEventHandler(async (event) => {
  try {
    // Fetch logs from Google Sheets
    const googleSheetsUrl = 'https://opensheet.elk.sh/1KDJblYZZv11UeJkzt-j05NeDuw34hq3XqfE5cqcOBpU/Record'
    
    console.log('📊 Fetching dashboard data from Google Sheets...')
    
    const fetchResponse = await fetch(googleSheetsUrl, {
      method: 'GET',
      headers: {
        'Accept': 'application/json',
        'User-Agent': 'Mozilla/5.0 (compatible; Nuxt/3.0)'
      }
    })
    
    if (!fetchResponse.ok) {
      throw new Error(`HTTP ${fetchResponse.status}: ${fetchResponse.statusText}`)
    }
    
    const response = await fetchResponse.json()
    console.log('✅ Google Sheets response received, rows:', Array.isArray(response) ? response.length : 'invalid')
    
    if (!Array.isArray(response)) {
      console.error('❌ Invalid response format:', response)
      throw new Error('Invalid response from Google Sheets - expected array')
    }
    
    // Log sample data for debugging
    if (response.length > 0) {
      console.log('📋 Sample Google Sheets row:', response[0])
      console.log('📋 Available columns:', Object.keys(response[0]))
    }
    
    // Transform Google Sheets data
    const logs = response.map((row: any) => ({
      fingerprintId: parseInt(row.FingerprintID) || parseInt(row.fingerprintId) || -1,
      status: row.Status || row.status || 'unknown',
      confidence: parseInt(row.Confidence) || parseInt(row.confidence) || 0,
      timestamp: row.Timestamp || row.timestamp || new Date().toISOString(),
      userName: row.UserName || row.userName || row.name || 'Unknown'
    }))
    
    console.log('✅ Transformed logs count:', logs.length)
    
    const now = new Date()
    const today = new Date(now.getFullYear(), now.getMonth(), now.getDate())
    const thisWeek = new Date(now.getTime() - 7 * 24 * 60 * 60 * 1000)
    
    // Calculate stats from Google Sheets data
    const todayLogs = logs.filter(log => {
      const logDate = new Date(log.timestamp)
      return logDate >= today
    }).length
    
    const weekLogs = logs.filter(log => {
      const logDate = new Date(log.timestamp)
      return logDate >= thisWeek
    }).length
    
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
    
    // Daily stats for chart (last 7 days)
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
        date: startOfDay.toISOString().split('T')[0],
        granted,
        denied,
        total: granted + denied
      })
    }
    
    // Get users from MongoDB (if available)
    let totalUsers = 0
    let activeUsers = 0
    
    try {
      if (User.db && User.db.readyState === 1) {
        totalUsers = await User.countDocuments()
        activeUsers = await User.countDocuments({ status: 'active' })
      }
    } catch (userError) {
      console.log('⚠️  MongoDB not available, using default user counts')
    }
    
    return {
      success: true,
      data: {
        users: {
          total: totalUsers,
          active: activeUsers,
          inactive: totalUsers - activeUsers
        },
        access: {
          today: todayLogs,
          week: weekLogs,
          month: logs.length, // Total logs as month count
          grantedToday,
          deniedToday
        },
        recentLogs,
        dailyStats
      }
    }
  } catch (error: any) {
    console.error('❌ Dashboard API error:', error)
    return {
      success: false,
      error: `Google Sheets API Error: ${error.message}`,
      data: {
        users: { total: 0, active: 0, inactive: 0 },
        access: { today: 0, week: 0, month: 0, grantedToday: 0, deniedToday: 0 },
        recentLogs: [],
        dailyStats: []
      },
      debug: {
        url: 'https://opensheet.elk.sh/1KDJblYZZv11UeJkzt-j05NeDuw34hq3XqfE5cqcOBpU/Record',
        timestamp: new Date().toISOString()
      }
    }
  }
})
