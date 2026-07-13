#!/bin/bash

# Build script for Render deployment
set -e  # Exit on any error

echo "🚀 Starting build process..."

# Check Node version
echo "📋 Node version: $(node --version)"
echo "📋 NPM version: $(npm --version)"

# Install dependencies
echo "📦 Installing dependencies..."
npm install --prefer-offline --no-audit

# Build the application
echo "🔨 Building application..."
npm run build

# Verify build output
if [ ! -d ".output" ]; then
    echo "❌ Build failed - .output directory not found"
    exit 1
fi

echo "✅ Build completed successfully!"
echo "📁 Build output size: $(du -sh .output)"