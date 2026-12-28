export const SegmentedControl = {
    name: 'SegmentedControl',
    props: {
      options: {
        type: Array,
        required: true
      },
      modelValue: {
        type: [String, Number],
        required: true
      },
      disabled: {
        type: Boolean,
        default: false
      },
      mono: {
        type: Boolean,
        default: false
      },
      ariaLabel: {
        type: String,
        default: ''
      }
    },
    emits: ['update:modelValue'],
    template: `
      <div
        class="flex items-center rounded border border-border overflow-hidden shrink-0"
        role="group"
        :aria-label="ariaLabel || undefined"
      >
        <button
          v-for="opt in options"
          :key="opt.value"
          type="button"
          class="px-2 py-1 text-[11px] border-r last:border-r-0 border-border transition-colors disabled:opacity-40 disabled:cursor-not-allowed"
          :class="[
            mono ? 'mono-num' : '',
            modelValue === opt.value
              ? 'bg-surface-hover text-accent'
              : 'text-text-muted hover:text-text'
          ]"
          :aria-pressed="modelValue === opt.value"
          :disabled="disabled"
          @click="$emit('update:modelValue', opt.value)"
        >{{ opt.label }}</button>
      </div>
    `
  };
