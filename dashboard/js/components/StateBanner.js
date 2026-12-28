export const StateBanner = {
    name: 'StateBanner',
    props: {
      tone: {
        type: String,
        default: 'empty' // loading | error | empty
      },
      title: {
        type: String,
        default: ''
      },
      message: {
        type: String,
        default: ''
      }
    },
    template: `
      <div
        v-if="tone === 'loading'"
        class="bg-surface border border-border rounded-md p-10 text-center text-text-secondary"
      >
        <slot>{{ message }}</slot>
      </div>

      <div
        v-else-if="tone === 'error'"
        class="bg-surface border border-[#4a2b2b] rounded-md p-6 space-y-2"
        role="alert"
      >
        <div v-if="title" class="text-[#e09393] font-medium">{{ title }}</div>
        <div class="text-text-secondary text-[12px] break-words">
          <slot>{{ message }}</slot>
        </div>
      </div>

      <div
        v-else
        class="bg-surface border border-border rounded-md p-10 text-center text-text-muted space-y-2"
      >
        <div v-if="title" class="text-text-secondary">{{ title }}</div>
        <div class="text-[12px]">
          <slot>{{ message }}</slot>
        </div>
      </div>
    `
  };
