# Role
Expert UI/UX Designer & Frontend Developer

# Goal
Finalize the `app/design-test/page.tsx` with specific user feedback applied.
Create a **"Raw & Hip"** look using **Noise Textures** and **Bold Typography**.

# 1. Key Design Updates (Apply Strictly)

## A. Hero Section Content
- **Main Copy (Korean)**: "**취향을 플렉스하다**"
  - Font: `font-daegu`
  - Size: Very Large (`text-5xl` to `text-7xl`)
  - Color: White
- **Sub Copy (English)**: "**FLEX YOUR TASTE**"
  - Font: Standard Sans-serif
  - Style: Uppercase, Wide Spacing (`tracking-[0.5em]`), Small size, Zinc-400 color.
- **Brand Logo**: "HOFLEX" (Keep it massive at the top or integrated).

## B. Visual Style: "Noisy Grayscale"
- **Background Strategy**: Instead of a random photo, use a **CSS-generated Noise Texture**.
  - Base: Deep Black / Dark Gray Gradient (`bg-gradient-to-b from-zinc-900 to-black`).
  - Texture: An overlay with `opacity-20` representing film grain or static noise to give a "Raw/Industrial" vibe.
- **Accent**: Keep the **Neon Lime (`#ccff00`)** for buttons and highlights to pop against the monochrome background.

# 2. Layout Strategy

## Mobile (< 768px): "The Infinite Feed"
- Use CSS Scroll Snap (`snap-y snap-mandatory`).
- Each movie section should take up **100vh (Full Screen)**.
- The user scrolls down like TikTok/Reels, and the next movie poster snaps into view.

## Desktop (>= 768px): "The Digital Gallery"
- Use a **Masonry Grid** layout.
- Cards should have different aspect ratios or staggered placement to look like an art gallery.