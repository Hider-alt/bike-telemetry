export const AppIcon = {
    name: 'AppIcon',
    props: {
      name: {
        type: String,
        required: true
      },
      extraClass: {
        type: String,
        default: 'w-3.5 h-3.5'
      }
    },
    template: `
      <svg
        v-if="name === 'play'"
        :class="extraClass"
        viewBox="0 0 24 24"
        fill="currentColor"
        aria-hidden="true"
      >
        <path d="M8 5v14l11-7z" />
      </svg>

      <svg
        v-else-if="name === 'pause'"
        :class="extraClass"
        viewBox="0 0 24 24"
        fill="currentColor"
        aria-hidden="true"
      >
        <path d="M6 5h4v14H6zm8 0h4v14h-4z" />
      </svg>

      <svg
        v-else-if="name === 'chevron-right'"
        :class="extraClass"
        viewBox="0 0 24 24"
        fill="none"
        stroke="currentColor"
        stroke-width="2"
        aria-hidden="true"
      >
        <path stroke-linecap="round" stroke-linejoin="round" d="M9 5l7 7-7 7" />
      </svg>

      <svg
        v-else-if="name === 'expand'"
        :class="extraClass"
        viewBox="0 0 24 24"
        fill="none"
        stroke="currentColor"
        stroke-width="2"
        aria-hidden="true"
      >
        <path stroke-linecap="round" stroke-linejoin="round" d="M4 9V4h5M20 9V4h-5M4 15v5h5M20 15v5h-5" />
      </svg>

      <svg
        v-else-if="name === 'compress'"
        :class="extraClass"
        viewBox="0 0 24 24"
        fill="none"
        stroke="currentColor"
        stroke-width="2"
        aria-hidden="true"
      >
        <path stroke-linecap="round" stroke-linejoin="round" d="M9 4v5H4M15 4v5h5M9 20v-5H4M15 20v-5h5" />
      </svg>

      <svg
        v-else-if="name === 'upload'"
        :class="extraClass"
        viewBox="0 0 24 24"
        fill="none"
        stroke="currentColor"
        stroke-width="2"
        aria-hidden="true"
      >
        <path stroke-linecap="round" stroke-linejoin="round" d="M21 15v4a2 2 0 01-2 2H5a2 2 0 01-2-2v-4M17 8l-5-5-5 5M12 3v12" />
      </svg>
    `
  };
