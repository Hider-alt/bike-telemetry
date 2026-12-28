const { ref, computed, onMounted, onBeforeUnmount } = Vue;

export const ChartCard = {
    name: 'ChartCard',
    props: {
      chartId: {
        type: String,
        required: true
      },
      title: {
        type: String,
        required: true
      },
      unit: {
        type: String,
        default: ''
      },
      size: {
        type: String,
        default: 'normal' // normal | compact | tall
      },
      variant: {
        type: String,
        default: 'surface' // surface | nested
      },
      spanFull: {
        type: Boolean,
        default: false
      },
      badge: {
        type: String,
        default: ''
      },
      unavailable: {
        type: Boolean,
        default: false
      },
      unavailableText: {
        type: String,
        default: 'Dati assenti'
      },
      readouts: {
        type: Array,
        default: () => []
      }
    },
    emits: ['mount-chart', 'unmount-chart'],
    setup(props, { emit }) {
      const chartEl = ref(null);

      const boxClass = computed(() => {
        if (props.size === 'compact') return 'chart-box-compact';
        if (props.size === 'tall') return 'chart-box-tall';
        return 'chart-box';
      });

      const surfaceClass = computed(() =>
        props.variant === 'nested' ? 'bg-bg' : 'bg-surface'
      );

      const headerPadClass = computed(() =>
        props.variant === 'nested' ? 'py-1.5' : 'py-2'
      );

      const unitClass = computed(() =>
        props.unit === '°'
          ? 'text-[16px] leading-none text-text-secondary font-normal'
          : 'text-[11px] text-text-muted'
      );

      onMounted(() => {
        emit('mount-chart', { id: props.chartId, el: chartEl.value });
      });

      onBeforeUnmount(() => {
        emit('unmount-chart', props.chartId);
      });

      return {
        chartEl,
        boxClass,
        surfaceClass,
        headerPadClass,
        unitClass
      };
    },
    template: `
      <div
        class="isolate border border-border rounded-md overflow-hidden"
        :class="[surfaceClass, spanFull ? 'xl:col-span-2' : '']"
      >
        <div
          class="px-3 border-b border-border flex flex-wrap items-center justify-between gap-2"
          :class="headerPadClass"
        >
          <div class="flex items-center gap-2 min-w-0">
            <h3 class="text-[12px] font-medium truncate">{{ title }}</h3>
            <span v-if="unit" :class="unitClass">{{ unit }}</span>
            <span
              v-if="badge"
              class="text-[10px] px-1.5 py-0.5 rounded border border-border text-text-muted shrink-0"
            >{{ badge }}</span>
          </div>
          <div v-if="readouts.length > 0" class="mono-num text-[11px] flex items-center gap-3 shrink-0">
            <span
              v-for="(item, idx) in readouts"
              :key="idx"
              :style="{ color: item.color }"
            >{{ item.text }}</span>
          </div>
        </div>
        <div class="relative p-2">
          <div
            ref="chartEl"
            :class="[boxClass, { 'opacity-0 pointer-events-none': unavailable }]"
          ></div>
          <div
            v-if="unavailable"
            class="absolute inset-0 flex items-center justify-center text-text-muted text-[12px]"
          >{{ unavailableText }}</div>
        </div>
      </div>
    `
  };
