#!/bin/bash

# Start script for production
echo "🚀 Starting Fingerprint Admin Dashboard..."

# Check if build output exists
if [ ! -d ".output" ]; then
    echo "❌ Build output not found. Please run build first."
    exit 1
fi

# Set production environment
export NODE_ENV=production

# Start the application
echo "✅ Starting server..."
node .output/server/index.mjs