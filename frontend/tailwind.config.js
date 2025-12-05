/** @type {import('tailwindcss').Config} */
export default {
  content: [
    "./index.html",
    "./src/**/*.{js,ts,jsx,tsx}",
  ],
  theme: {
    extend: {
      fontFamily: {
        'daegu': ['Daegu Bukseongro', 'system-ui', 'sans-serif'],
      },
    },
  },
  plugins: [],
}