import User from '~/server/models/User'

export default defineEventHandler(async (event) => {
  try {
    const body = await readBody(event)

    // Validate required fields
    if (!body.template) {
      return {
        success: false,
        error: 'Fingerprint template is required'
      }
    }

    // Get all active users for comparison
    const users = await User.find({ isActive: true })

    if (users.length === 0) {
      console.log('❌ No users enrolled in database')

      return {
        success: true,
        match: false,
        message: 'No users enrolled'
      }
    }

    // Extract fingerprint ID from local template
    let fingerprintId = null
    let confidence = 0

    // Parse local template format: LOCAL_MATCH_ID1_CONF264_TIME100467_SYS0
    if (body.template.includes('LOCAL_MATCH_ID')) {
      const idMatch = body.template.match(/LOCAL_MATCH_ID(\d+)/)
      const confMatch = body.template.match(/CONF(\d+)/)

      if (idMatch) {
        fingerprintId = parseInt(idMatch[1])
        console.log(`📋 Extracted fingerprint ID: ${fingerprintId}`)
      }

      if (confMatch) {
        confidence = parseInt(confMatch[1])
        console.log(`📊 Extracted confidence: ${confidence}%`)
      }
    }

    // Find user by fingerprint ID
    let bestMatch = null

    if (fingerprintId) {
      bestMatch = await User.findOne({
        fingerprintId: fingerprintId,
        isActive: true
      })

      if (bestMatch) {
        console.log(`✅ Found user by ID: ${bestMatch.name} (ID: ${fingerprintId})`)
      } else {
        console.log(`❌ No user found with fingerprint ID: ${fingerprintId}`)
      }
    } else {
      console.log('❌ Could not extract fingerprint ID from template')
    }

    if (bestMatch) {
      // Toggle online status for the whole GROUP
      // Group: User ID * 10
      const fingerGroup = Math.floor(bestMatch.fingerprintId / 10)
      const startId = fingerGroup * 10
      const endId = startId + 9

      // Get current status of the group (any online = online)
      const groupUsers = await User.find({
        fingerprintId: { $gte: startId, $lte: endId }
      })

      const isCurrentlyOnline = groupUsers.some(u => u.isOnline)
      const newStatus = !isCurrentlyOnline // Toggle

      // Update ALL fingerprints in this group
      await User.updateMany(
        { fingerprintId: { $gte: startId, $lte: endId } },
        {
          $set: {
            isOnline: newStatus,
            lastAccess: new Date()
          }
        }
      )

      const statusText = newStatus ? 'ONLINE' : 'OFFLINE'
      const actionText = newStatus ? 'Check-in' : 'Check-out'

      console.log(`✅ User matched: ${bestMatch.name} (ID: ${bestMatch.fingerprintId}, Group: ${fingerGroup})`)
      console.log(`🔄 Group Status changed: ${isCurrentlyOnline ? 'ONLINE' : 'OFFLINE'} → ${statusText} (${actionText})`)

      return {
        success: true,
        match: true,
        fingerprint: {
          fingerprintId: bestMatch.fingerprintId,
          name: bestMatch.name,
          confidence: confidence,
          isOnline: newStatus, // Return new status
          action: actionText,
          status: statusText
        }
      }
    } else if (fingerprintId) {
      // Auto-create user if fingerprint ID exists but no user in database
      console.log(`🔄 Auto-creating user for fingerprint ID: ${fingerprintId}`)

      const newUser = new User({
        fingerprintId: fingerprintId,
        name: `User-${fingerprintId}`,
        template: body.template,
        isActive: true,
        isOnline: true, // First scan = Check-in
        enrolledAt: new Date(),
        lastAccess: new Date()
      })

      await newUser.save()

      console.log(`✅ Auto-created user: ${newUser.name} (ID: ${fingerprintId})`)
      console.log(`🔄 First scan = Check-in (ONLINE)`)

      return {
        success: true,
        match: true,
        fingerprint: {
          fingerprintId: newUser.fingerprintId,
          name: newUser.name,
          confidence: confidence,
          isOnline: newUser.isOnline,
          action: 'Check-in',
          status: 'ONLINE'
        }
      }
    } else {
      console.log('❌ No matching user found in database')

      return {
        success: true,
        match: false,
        message: 'No matching fingerprint found'
      }
    }

  } catch (error) {
    console.error('❌ Error verifying fingerprint:', error)
    return {
      success: false,
      error: 'Failed to verify fingerprint'
    }
  }
})

// Simple template comparison function (replace with real algorithm)
function compareTemplates(template1: string, template2: string): number {
  if (template1 === template2) {
    return 100 // Perfect match
  }

  // Simple similarity calculation
  const len1 = template1.length
  const len2 = template2.length
  const maxLen = Math.max(len1, len2)

  if (maxLen === 0) return 0

  let matches = 0
  const minLen = Math.min(len1, len2)

  for (let i = 0; i < minLen; i++) {
    if (template1[i] === template2[i]) {
      matches++
    }
  }

  return Math.round((matches / maxLen) * 100)
}