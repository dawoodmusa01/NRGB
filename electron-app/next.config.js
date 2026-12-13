/** @type {import('next').NextConfig} */
const nextConfig = {
  output: 'export',
  eslint: { ignoreDuringBuilds: true },
  images: { unoptimized: true },
  productionBrowserSourceMaps: false,
  experimental: {
    // Only the icons actually used ship; browserslist (Chrome >= 120,
    // the Electron Chromium floor) keeps legacy polyfills out.
    optimizePackageImports: ['lucide-react'],
  },
};
module.exports = nextConfig;
