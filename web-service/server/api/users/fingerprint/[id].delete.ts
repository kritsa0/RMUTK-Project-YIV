import User from '~/server/models/User'

export default defineEventHandler(async (event) => {
    try {
        const idParam = getRouterParam(event, 'id')

        if (!idParam) {
            return {
                success: false,
                error: 'Fingerprint ID is required'
            }
        }

        const query = getQuery(event)
        const isUserDelete = query.type === 'user'

        const fingerprintId = parseInt(idParam)
        // Allow 0 for User 0 (assuming fingerprint ID for User 0 is 0-99)
        if (isNaN(fingerprintId) || fingerprintId < 0 || fingerprintId > 9999) {
            return {
                success: false,
                error: isUserDelete ? 'Invalid User ID (0-99)' : 'Invalid Fingerprint ID (1-9999)'
            }
        }

        if (isUserDelete) {
            // Delete Group: range [userID*10, userID*10+9]
            // e.g. User 2 -> 20-29.
            const startId = fingerprintId * 10
            const endId = startId + 9

            const result = await User.deleteMany({
                fingerprintId: { $gte: startId, $lte: endId }
            })

            console.log(`🗑️ User Group ${fingerprintId} deleted: ${result.deletedCount} fingerprints removed (Range ${startId}-${endId}).`)

            return {
                success: true,
                message: `User Group ${fingerprintId} deleted`,
                deletedCount: result.deletedCount
            }
        }

        // Delete user by fingerprintId
        const user = await User.findOneAndDelete({ fingerprintId: fingerprintId })

        if (!user) {
            return {
                success: true,
                message: 'User not found in DB (already clean)'
            }
        }

        console.log(`🗑️ User deleted by FP ID: ${user.name} (FP ID: ${user.fingerprintId})`)

        return {
            success: true,
            message: 'User deleted successfully'
        }

    } catch (error) {
        console.error('❌ Error deleting user by FP ID:', error)
        return {
            success: false,
            error: 'Failed to delete user'
        }
    }
})
