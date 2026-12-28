import * as imu from '../core/imu.js';
import { GRAVITY_MS2, IMU_MAPPING } from '../core/config.js';
import { signed } from '../core/formatters.js';

export const PALETTE = Object.freeze({
    blue: '#5b9bd5',
    teal: '#4db6ac',
    amber: '#e0a458',
    rose: '#c97b84',
    qR: '#7c98b3',
    qI: '#8fa89b',
    qJ: '#b8a99a',
    qK: '#9a8c98',
    grid: '#22262c',
    axisLine: '#2d333d',
    zeroLine: '#4b5563',
    label: '#767e8b',
    pointer: '#4b5563',
    tooltipBg: '#1b1e23',
    tooltipBorder: '#39404b',
    text: '#e8eaed'
  });

  function makeInsideDataZoom(xAxisIndex) {
    return {
      type: 'inside',
      xAxisIndex,
      filterMode: 'none'
    };
  }

  function makeTooltipPosition(topMargin, bottomMargin) {
    return (point, _params, _dom, _rect, size) => {
      const [x, y] = point;
      const boxW = size.contentSize[0];
      const viewW = size.viewSize[0];
      const left = x + 14 + boxW <= viewW ? x + 14 : Math.max(8, x - boxW - 14);
      const top = Math.max(topMargin, Math.min(y - 12, size.viewSize[1] - size.contentSize[1] - bottomMargin));
      return [left, top];
    };
  }

  function buildAttitudeOption(session, ctx) {
    const labels = session.labels;
    const rows = session.rows;
    const offsetMode = (ctx && ctx.imuOffsetMode) || 'raw';
    const offsets = imu.computeRawOffsets(rows, offsetMode);

    const n = rows.length;
    const rollData = new Array(n);
    const pitchData = new Array(n);
    for (let i = 0; i < n; i += 1) {
      if (offsetMode !== 'raw' && imu.isUninitializedRow(rows[i])) {
        rollData[i] = null;
        pitchData[i] = null;
      } else {
        rollData[i] = imu.mapRollDeg(rows[i], offsets.roll);
        pitchData[i] = imu.mapPitchDeg(rows[i], offsets.pitch);
      }
    }

    const rollBound = imu.angleBound(rollData);
    const pitchBound = imu.angleBound(pitchData);

    const commonXAxis = {
      type: 'category',
      data: labels,
      boundaryGap: false,
      axisLine: { lineStyle: { color: PALETTE.axisLine } },
      axisTick: { show: false }
    };

    return {
      animation: false,
      backgroundColor: 'transparent',
      title: [
        {
          text: 'Roll (°) — SX / DX',
          left: 56,
          top: 2,
          textStyle: { color: '#a1a8b3', fontSize: 10.5, fontWeight: 500 }
        },
        {
          text: 'Pitch (°) — Giù / Su',
          left: 56,
          top: '51%',
          textStyle: { color: '#a1a8b3', fontSize: 10.5, fontWeight: 500 }
        }
      ],
      grid: [
        { left: 56, right: 16, top: 22, height: '34%' },
        { left: 56, right: 16, top: '60%', bottom: 24 }
      ],
      axisPointer: {
        link: [{ xAxisIndex: 'all' }],
        lineStyle: { color: PALETTE.pointer, width: 1 }
      },
      tooltip: {
        trigger: 'axis',
        confine: true,
        transitionDuration: 0,
        backgroundColor: PALETTE.tooltipBg,
        borderColor: PALETTE.tooltipBorder,
        borderWidth: 1,
        extraCssText: 'box-shadow:none;border-radius:4px;padding:6px 8px;',
        position: makeTooltipPosition(18, 24),
        textStyle: {
          color: PALETTE.text,
          fontSize: 11,
          fontFamily: 'ui-monospace, SFMono-Regular, Menlo, Monaco, Consolas, monospace'
        },
        axisPointer: {
          type: 'line',
          lineStyle: { color: PALETTE.pointer, width: 1, type: 'solid' }
        },
        formatter: (params) => {
          if (!Array.isArray(params) || params.length === 0) return '';
          const idx = params[0].dataIndex;
          const t = labels[idx] || '';
          const r = rollData[idx];
          const p = pitchData[idx];
          if (r === null || p === null) {
            return `<div style="color:#a1a8b3;margin-bottom:3px">${t}</div><div style="color:#6f7682">—</div>`;
          }
          const rColor = Math.abs(r) < IMU_MAPPING.angleDeadzoneDeg ? '#a1a8b3' : (r > 0 ? PALETTE.blue : PALETTE.teal);
          const pColor = Math.abs(p) < IMU_MAPPING.angleDeadzoneDeg ? '#a1a8b3' : (p > 0 ? PALETTE.amber : PALETTE.rose);
          return [
            `<div style="color:#a1a8b3;margin-bottom:3px">${t}</div>`,
            `<div style="display:flex;align-items:center;gap:6px"><span style="width:7px;height:7px;border-radius:99px;background:${rColor};display:inline-block"></span><span>Roll: <strong style="color:${rColor}">${imu.formatRoll(r, 2)}</strong></span></div>`,
            `<div style="display:flex;align-items:center;gap:6px"><span style="width:7px;height:7px;border-radius:99px;background:${pColor};display:inline-block"></span><span>Pitch: <strong style="color:${pColor}">${imu.formatPitch(p, 2)}</strong></span></div>`
          ].join('');
        }
      },
      dataZoom: [
        makeInsideDataZoom([0, 1])
      ],
      xAxis: [
        {
          ...commonXAxis,
          gridIndex: 0,
          axisLabel: { show: false }
        },
        {
          ...commonXAxis,
          gridIndex: 1,
          axisLabel: {
            color: PALETTE.label,
            fontSize: 10,
            fontFamily: 'ui-monospace, SFMono-Regular, Menlo, Monaco, Consolas, monospace',
            hideOverlap: true,
            alignMinLabel: 'left',
            alignMaxLabel: 'right'
          }
        }
      ],
      yAxis: [
        {
          type: 'value',
          gridIndex: 0,
          min: -rollBound,
          max: rollBound,
          interval: rollBound,
          axisLine: { show: false },
          axisTick: { show: false },
          splitLine: {
            lineStyle: {
              color: [PALETTE.grid, PALETTE.zeroLine, PALETTE.grid],
              type: ['solid', 'dashed', 'solid'],
              width: 1
            }
          },
          axisLabel: {
            color: PALETTE.label,
            fontSize: 9.5,
            fontFamily: 'ui-monospace, SFMono-Regular, Menlo, Monaco, Consolas, monospace',
            formatter: (v) => {
              if (v > 0) return `${Math.abs(v)}° DX`;
              if (v < 0) return `${Math.abs(v)}° SX`;
              return '0°';
            }
          }
        },
        {
          type: 'value',
          gridIndex: 1,
          min: -pitchBound,
          max: pitchBound,
          interval: pitchBound,
          axisLine: { show: false },
          axisTick: { show: false },
          splitLine: {
            lineStyle: {
              color: [PALETTE.grid, PALETTE.zeroLine, PALETTE.grid],
              type: ['solid', 'dashed', 'solid'],
              width: 1
            }
          },
          axisLabel: {
            color: PALETTE.label,
            fontSize: 9.5,
            fontFamily: 'ui-monospace, SFMono-Regular, Menlo, Monaco, Consolas, monospace',
            formatter: (v) => {
              if (v > 0) return `${Math.abs(v)}° Su`;
              if (v < 0) return `${Math.abs(v)}° Giù`;
              return '0°';
            }
          }
        }
      ],
      visualMap: [
        {
          show: false,
          type: 'piecewise',
          seriesIndex: 0,
          dimension: 1,
          pieces: [
            { gte: -rollBound * 2, lt: 0, color: PALETTE.teal },
            { gte: 0, lte: rollBound * 2, color: PALETTE.blue }
          ]
        },
        {
          show: false,
          type: 'piecewise',
          seriesIndex: 1,
          dimension: 1,
          pieces: [
            { gte: -pitchBound * 2, lt: 0, color: PALETTE.rose },
            { gte: 0, lte: pitchBound * 2, color: PALETTE.amber }
          ]
        }
      ],
      series: [
        {
          name: 'Roll',
          type: 'line',
          xAxisIndex: 0,
          yAxisIndex: 0,
          data: rollData,
          showSymbol: false,
          symbol: 'circle',
          symbolSize: 5,
          lineStyle: { width: 1.5 },
          areaStyle: { origin: 0, opacity: 0.22 },
          emphasis: { disabled: true }
        },
        {
          name: 'Pitch',
          type: 'line',
          xAxisIndex: 1,
          yAxisIndex: 1,
          data: pitchData,
          showSymbol: false,
          symbol: 'circle',
          symbolSize: 5,
          lineStyle: { width: 1.5 },
          areaStyle: { origin: 0, opacity: 0.22 },
          emphasis: { disabled: true }
        }
      ]
    };
  }

  function buildAccelOption(session, ctx) {
    const labels = session.labels;
    const unit = (ctx && ctx.accelUnit) || 'g';
    const smoothWindow = (ctx && ctx.accelSmooth) || 1;
    const showVertical = Boolean(ctx && ctx.accelShowVertical);
    const unitLabel = unit === 'g' ? 'g' : 'm/s²';
    const factor = unit === 'g' ? 1 / GRAVITY_MS2 : 1;

    const d = imu.buildAccelSeries(session, smoothWindow);
    const lonDisplay = imu.toDisplayAccel(d.lon, unit);
    const latDisplay = imu.toDisplayAccel(d.lat, unit);
    const vertDisplay = imu.toDisplayAccel(d.vert, unit);

    // Share one symmetric scale between Long and Lat so braking vs cornering forces are directly comparable
    const maxHorizMs2 = Math.max(d.maxGas, d.maxBrake, d.maxLeft, d.maxRight, 0.25);
    const horizBound = imu.accelBound(maxHorizMs2 * factor, unit);
    const vertBound = imu.accelBound(Math.max(d.maxVertAbs, 0.25) * factor, unit);

    const fmtMag = (v) => {
      const dec = unit === 'g' ? (horizBound < 0.5 ? 2 : 1) : (horizBound <= 3 ? 1 : 0);
      return `${Math.abs(v).toFixed(dec)}${unit === 'g' ? 'g' : ''}`;
    };

    const fmtVert = (v) => {
      if (Math.abs(v) < 1e-6) return '0';
      const dec = unit === 'g' ? (vertBound < 0.5 ? 2 : 1) : (vertBound <= 3 ? 1 : 0);
      return `${v > 0 ? '+' : '−'}${Math.abs(v).toFixed(dec)}${unit === 'g' ? 'g' : ''}`;
    };

    const commonXAxis = {
      type: 'category',
      data: labels,
      boundaryGap: false,
      axisLine: { lineStyle: { color: PALETTE.axisLine } },
      axisTick: { show: false }
    };

    const bottomXAxisLabel = {
      color: PALETTE.label,
      fontSize: 10,
      fontFamily: 'ui-monospace, SFMono-Regular, Menlo, Monaco, Consolas, monospace',
      hideOverlap: true,
      alignMinLabel: 'left',
      alignMaxLabel: 'right'
    };

    const zeroSplitLine = {
      lineStyle: {
        color: [PALETTE.grid, PALETTE.zeroLine, PALETTE.grid],
        type: ['solid', 'dashed', 'solid'],
        width: 1
      }
    };

    const axisLabelMono = {
      color: PALETTE.label,
      fontSize: 9.5,
      fontFamily: 'ui-monospace, SFMono-Regular, Menlo, Monaco, Consolas, monospace'
    };

    const titles = showVertical
      ? [
          { text: 'Longitudinale — Freno / Gas', left: 68, top: 2, textStyle: { color: '#a1a8b3', fontSize: 10.5, fontWeight: 500 } },
          { text: 'Laterale — SX / DX', left: 68, top: '34%', textStyle: { color: '#a1a8b3', fontSize: 10.5, fontWeight: 500 } },
          { text: 'Verticale (Z)', left: 68, top: '67%', textStyle: { color: '#a1a8b3', fontSize: 10.5, fontWeight: 500 } }
        ]
      : [
          { text: 'Longitudinale — Freno / Gas', left: 68, top: 2, textStyle: { color: '#a1a8b3', fontSize: 10.5, fontWeight: 500 } },
          { text: 'Laterale — SX / DX', left: 68, top: '50%', textStyle: { color: '#a1a8b3', fontSize: 10.5, fontWeight: 500 } }
        ];

    const grids = showVertical
      ? [
          { left: 68, right: 16, top: 18, height: '23%' },
          { left: 68, right: 16, top: '41%', height: '22%' },
          { left: 68, right: 16, top: '74%', bottom: 22 }
        ]
      : [
          { left: 68, right: 16, top: 20, height: '35%' },
          { left: 68, right: 16, top: '59%', bottom: 22 }
        ];

    const xAxes = showVertical
      ? [
          { ...commonXAxis, gridIndex: 0, axisLabel: { show: false } },
          { ...commonXAxis, gridIndex: 1, axisLabel: { show: false } },
          { ...commonXAxis, gridIndex: 2, axisLabel: bottomXAxisLabel }
        ]
      : [
          { ...commonXAxis, gridIndex: 0, axisLabel: { show: false } },
          { ...commonXAxis, gridIndex: 1, axisLabel: bottomXAxisLabel }
        ];

    const yAxes = [
      {
        type: 'value',
        gridIndex: 0,
        min: -horizBound,
        max: horizBound,
        interval: horizBound,
        axisLine: { show: false },
        axisTick: { show: false },
        splitLine: zeroSplitLine,
        axisLabel: {
          ...axisLabelMono,
          formatter: (v) => {
            if (v > 0) return `${fmtMag(v)} Gas`;
            if (v < 0) return `${fmtMag(v)} Freno`;
            return '0';
          }
        }
      },
      {
        type: 'value',
        gridIndex: 1,
        min: -horizBound,
        max: horizBound,
        interval: horizBound,
        axisLine: { show: false },
        axisTick: { show: false },
        splitLine: zeroSplitLine,
        axisLabel: {
          ...axisLabelMono,
          formatter: (v) => {
            if (v > 0) return `${fmtMag(v)} DX`;
            if (v < 0) return `${fmtMag(v)} SX`;
            return '0';
          }
        }
      }
    ];

    if (showVertical) {
      yAxes.push({
        type: 'value',
        gridIndex: 2,
        min: -vertBound,
        max: vertBound,
        interval: vertBound,
        axisLine: { show: false },
        axisTick: { show: false },
        splitLine: zeroSplitLine,
        axisLabel: {
          ...axisLabelMono,
          formatter: fmtVert
        }
      });
    }

    const visualMaps = [
      {
        show: false,
        type: 'piecewise',
        seriesIndex: 0,
        dimension: 1,
        pieces: [
          { gte: -horizBound * 2, lt: 0, color: PALETTE.rose },
          { gte: 0, lte: horizBound * 2, color: PALETTE.amber }
        ]
      },
      {
        show: false,
        type: 'piecewise',
        seriesIndex: 1,
        dimension: 1,
        pieces: [
          { gte: -horizBound * 2, lt: 0, color: PALETTE.teal },
          { gte: 0, lte: horizBound * 2, color: PALETTE.blue }
        ]
      }
    ];

    const seriesList = [
      {
        name: 'Longitudinale (Gas/Freno)',
        type: 'line',
        xAxisIndex: 0,
        yAxisIndex: 0,
        data: lonDisplay,
        showSymbol: false,
        symbol: 'circle',
        symbolSize: 5,
        lineStyle: { width: 1.4 },
        areaStyle: { origin: 0, opacity: 0.24 },
        emphasis: { disabled: true }
      },
      {
        name: 'Laterale (SX/DX)',
        type: 'line',
        xAxisIndex: 1,
        yAxisIndex: 1,
        data: latDisplay,
        showSymbol: false,
        symbol: 'circle',
        symbolSize: 5,
        lineStyle: { width: 1.4 },
        areaStyle: { origin: 0, opacity: 0.24 },
        emphasis: { disabled: true }
      }
    ];

    if (showVertical) {
      seriesList.push({
        name: 'Verticale (Z)',
        type: 'line',
        xAxisIndex: 2,
        yAxisIndex: 2,
        data: vertDisplay,
        showSymbol: false,
        symbol: 'circle',
        symbolSize: 4,
        lineStyle: { width: 1.2, color: PALETTE.qI },
        itemStyle: { color: PALETTE.qI },
        areaStyle: { origin: 0, color: PALETTE.qI, opacity: 0.14 },
        emphasis: { disabled: true }
      });
    }

    return {
      animation: false,
      backgroundColor: 'transparent',
      title: titles,
      grid: grids,
      tooltip: {
        trigger: 'axis',
        confine: true,
        transitionDuration: 0,
        backgroundColor: PALETTE.tooltipBg,
        borderColor: PALETTE.tooltipBorder,
        borderWidth: 1,
        extraCssText: 'box-shadow:none;border-radius:4px;padding:6px 8px;',
        position: makeTooltipPosition(18, 24),
        textStyle: {
          color: PALETTE.text,
          fontSize: 11,
          fontFamily: 'ui-monospace, SFMono-Regular, Menlo, Monaco, Consolas, monospace'
        },
        axisPointer: {
          type: 'line',
          lineStyle: { color: PALETTE.pointer, width: 1, type: 'solid' }
        },
        formatter: (params) => {
          if (!Array.isArray(params) || params.length === 0) return '';
          const idx = params[0].dataIndex;
          const t = labels[idx] || '';
          const loMs2 = d.lon[idx];
          const laMs2 = d.lat[idx];
          const cMs2 = d.comb[idx];
          const loCol = Math.abs(loMs2) < IMU_MAPPING.accelDeadzoneMs2 ? '#a1a8b3' : (loMs2 > 0 ? PALETTE.amber : PALETTE.rose);
          const laCol = Math.abs(laMs2) < IMU_MAPPING.accelDeadzoneMs2 ? '#a1a8b3' : (laMs2 > 0 ? PALETTE.blue : PALETTE.teal);
          const lines = [
            `<div style="color:#a1a8b3;margin-bottom:3px">${t}</div>`,
            `<div style="display:flex;align-items:center;gap:6px"><span style="width:7px;height:7px;border-radius:99px;background:${loCol};display:inline-block"></span><span>Long: <strong style="color:${loCol}">${imu.formatLonAccel(loMs2, unit)}</strong></span></div>`,
            `<div style="display:flex;align-items:center;gap:6px"><span style="width:7px;height:7px;border-radius:99px;background:${laCol};display:inline-block"></span><span>Lat: <strong style="color:${laCol}">${imu.formatLatAccel(laMs2, unit)}</strong></span></div>`,
            `<div style="color:#a1a8b3;padding-left:13px">Tot: <strong style="color:#e8eaed">${imu.formatAccelValue(cMs2, unit)}</strong></div>`
          ];
          if (showVertical) {
            const vDisp = d.vert[idx] * factor;
            lines.push(`<div style="display:flex;align-items:center;gap:6px"><span style="width:7px;height:7px;border-radius:99px;background:${PALETTE.qI};display:inline-block"></span><span>Vert: <strong style="color:${PALETTE.qI}">${signed(vDisp, 2)} ${unitLabel}</strong></span></div>`);
          }
          return lines.join('');
        }
      },
      axisPointer: {
        link: [{ xAxisIndex: 'all' }],
        lineStyle: { color: PALETTE.pointer, width: 1 }
      },
      xAxis: xAxes,
      yAxis: yAxes,
      visualMap: visualMaps,
      dataZoom: [
        makeInsideDataZoom(showVertical ? [0, 1, 2] : [0, 1])
      ],
      series: seriesList
    };
  }

  function makeBaseOption(labels, yAxes, seriesList, options) {
    const opts = options || {};
    const hasRightAxis = Array.isArray(yAxes) && yAxes.length > 1;
    const dataZoom = [
      makeInsideDataZoom(0)
    ];

    if (opts.withSlider) {
      dataZoom.push({
        type: 'slider',
        xAxisIndex: 0,
        filterMode: 'none',
        height: 16,
        bottom: 6,
        borderColor: '#262a31',
        backgroundColor: '#121417',
        fillerColor: 'rgba(91, 155, 213, 0.22)',
        handleStyle: {
          color: '#5b9bd5',
          borderColor: '#0f1012'
        },
        moveHandleSize: 0,
        dataBackground: {
          lineStyle: { color: '#39404b', width: 1 },
          areaStyle: { color: 'rgba(91, 155, 213, 0.08)' }
        },
        selectedDataBackground: {
          lineStyle: { color: '#5b9bd5', width: 1 },
          areaStyle: { color: 'rgba(91, 155, 213, 0.16)' }
        },
        textStyle: {
          color: '#6f7682',
          fontSize: 10
        }
      });
    }

    return {
      animation: false,
      backgroundColor: 'transparent',
      grid: {
        top: 40,
        left: 52,
        right: hasRightAxis ? 52 : 24,
        bottom: opts.withSlider ? 48 : 26
      },
      legend: {
        top: 0,
        left: 'center',
        itemWidth: 12,
        itemHeight: 2,
        itemGap: 16,
        icon: 'rect',
        textStyle: {
          color: '#a1a8b3',
          fontSize: 11
        }
      },
      tooltip: {
        trigger: 'axis',
        confine: true,
        transitionDuration: 0,
        backgroundColor: PALETTE.tooltipBg,
        borderColor: PALETTE.tooltipBorder,
        borderWidth: 1,
        extraCssText: 'box-shadow:none;border-radius:4px;padding:6px 8px;',
        position: makeTooltipPosition(40, opts.withSlider ? 52 : 28),
        textStyle: {
          color: PALETTE.text,
          fontSize: 11,
          fontFamily: 'ui-monospace, SFMono-Regular, Menlo, Monaco, Consolas, monospace'
        },
        axisPointer: {
          type: 'line',
          lineStyle: {
            color: PALETTE.pointer,
            width: 1,
            type: 'solid'
          }
        }
      },
      axisPointer: {
        link: [{ xAxisIndex: 'all' }],
        lineStyle: {
          color: PALETTE.pointer,
          width: 1
        }
      },
      xAxis: {
        type: 'category',
        data: labels,
        boundaryGap: false,
        axisLine: { lineStyle: { color: PALETTE.axisLine } },
        axisTick: { show: false },
        axisLabel: {
          color: PALETTE.label,
          fontSize: 10,
          fontFamily: 'ui-monospace, SFMono-Regular, Menlo, Monaco, Consolas, monospace',
          hideOverlap: true,
          alignMinLabel: 'left',
          alignMaxLabel: 'right'
        }
      },
      yAxis: yAxes.map((ax, idx) => ({
        type: 'value',
        name: ax.name || '',
        nameGap: 8,
        nameTextStyle: {
          color: ax.color || PALETTE.label,
          fontSize: 10,
          align: idx === 0 ? 'left' : 'right'
        },
        position: idx === 0 ? 'left' : 'right',
        min: ax.min !== undefined ? ax.min : undefined,
        max: ax.max !== undefined ? ax.max : undefined,
        minInterval: ax.minInterval !== undefined ? ax.minInterval : undefined,
        scale: ax.scale !== undefined ? ax.scale : true,
        splitNumber: 4,
        axisLine: { show: false },
        axisTick: { show: false },
        splitLine: {
          show: idx === 0,
          lineStyle: { color: PALETTE.grid, width: 1 }
        },
        axisLabel: {
          color: PALETTE.label,
          fontSize: 10,
          fontFamily: 'ui-monospace, SFMono-Regular, Menlo, Monaco, Consolas, monospace'
        }
      })),
      dataZoom,
      series: seriesList.map((s) => ({
        name: s.name,
        type: 'line',
        yAxisIndex: s.yAxisIndex || 0,
        data: s.data,
        showSymbol: false,
        symbol: 'circle',
        symbolSize: 5,
        step: s.step || false,
        lineStyle: {
          width: s.width || 1.5,
          color: s.color,
          type: s.lineType || 'solid'
        },
        itemStyle: {
          color: s.color
        },
        emphasis: {
          disabled: true
        }
      }))
    };
  }

  export const MAIN_CHARTS = [
    {
      id: 'speed',
      title: 'Velocità',
      unit: 'km/h',
      size: 'normal',
      requiresCan: false,
      getBadge: (stats) => (!stats.hasCanData ? 'CAN: dati assenti' : ''),
      getReadouts: (row, stats, fmt) => {
        const items = [];
        if (stats.hasCanData) {
          items.push({ text: `CAN ${fmt.num(row.can_speed_kmh, 1)}`, color: PALETTE.blue });
        }
        items.push({ text: `GPS ${fmt.num(row.gps_speed_kmh, 1)}`, color: PALETTE.teal });
        return items;
      },
      buildOption: ({ labels, series, stats }) => {
        const speedSeries = stats.hasCanData
          ? [
              { name: 'CAN', data: series.can_speed_kmh, color: PALETTE.blue },
              { name: 'GPS', data: series.gps_speed_kmh, color: PALETTE.teal }
            ]
          : [{ name: 'GPS', data: series.gps_speed_kmh, color: PALETTE.teal }];
        return makeBaseOption(labels, [{ name: 'km/h', min: 0 }], speedSeries, { withSlider: true });
      }
    },
    {
      id: 'engine',
      title: 'Motore - RPM, Gas & Carico',
      unit: 'rpm / %',
      size: 'normal',
      requiresCan: true,
      unavailableText: 'Dati assenti',
      getReadouts: (row, stats, fmt) => {
        if (!stats.hasCanData) return [];
        return [
          { text: `${row.rpm} rpm`, color: PALETTE.blue },
          { text: `Gas ${fmt.num(row.throttle_pct, 1)}%`, color: PALETTE.teal },
          { text: `Load ${fmt.num(row.engine_load_pct, 1)}%`, color: PALETTE.amber }
        ];
      },
      buildOption: ({ labels, series }) =>
        makeBaseOption(
          labels,
          [
            { name: 'rpm', min: 0, color: PALETTE.blue },
            { name: '%', min: 0, max: 100, color: PALETTE.teal }
          ],
          [
            { name: 'RPM', data: series.rpm, color: PALETTE.blue, yAxisIndex: 0 },
            { name: 'Gas %', data: series.throttle_pct, color: PALETTE.teal, yAxisIndex: 1 },
            { name: 'Load %', data: series.engine_load_pct, color: PALETTE.amber, yAxisIndex: 1, width: 1.25 }
          ]
        )
    },
    {
      id: 'attitude',
      title: 'Orientamento IMU — Roll & Pitch',
      unit: '°',
      size: 'normal',
      customCard: true,
      requiresCan: false,
      buildOption: (session, ctx) => buildAttitudeOption(session, ctx)
    },
    {
      id: 'accel',
      title: 'Accelerazioni lineari',
      unit: 'm/s² (senza gravità)',
      size: 'normal',
      customCard: true,
      requiresCan: false,
      buildOption: (session, ctx) => buildAccelOption(session, ctx)
    },
    {
      id: 'temps',
      title: 'Temperature',
      unit: '°C',
      size: 'compact',
      requiresCan: true,
      unavailableText: 'Dati assenti',
      getReadouts: (row, stats, fmt) => {
        if (!stats.hasCanData) return [];
        return [
          { text: `Liquido raffr. ${fmt.num(row.coolant_temp_c, 1)}°C`, color: PALETTE.blue },
          { text: `IAT ${fmt.num(row.iat_temp_c, 1)}°C`, color: PALETTE.amber }
        ];
      },
      buildOption: ({ labels, series }) =>
        makeBaseOption(
          labels,
          [{ name: '°C' }],
          [
            { name: 'Liquido raffr.', data: series.coolant_temp_c, color: PALETTE.blue },
            { name: 'IAT', data: series.iat_temp_c, color: PALETTE.amber }
          ]
        )
    },
    {
      id: 'electrical',
      title: 'Tensione ECU & Pressione Baro',
      unit: 'V / kPa',
      size: 'compact',
      requiresCan: true,
      unavailableText: 'Dati assenti',
      getReadouts: (row, stats, fmt) => {
        if (!stats.hasCanData) return [];
        return [
          { text: `ECU ${fmt.num(row.ecu_voltage_v, 2)} V`, color: PALETTE.teal },
          { text: `Baro ${row.baro_kpa} kPa`, color: PALETTE.rose }
        ];
      },
      buildOption: ({ labels, series }) =>
        makeBaseOption(
          labels,
          [
            { name: 'V', color: PALETTE.teal },
            { name: 'kPa', color: PALETTE.rose }
          ],
          [
            { name: 'Tensione ECU', data: series.ecu_voltage_v, color: PALETTE.teal, yAxisIndex: 0 },
            { name: 'Baro', data: series.baro_kpa, color: PALETTE.rose, yAxisIndex: 1 }
          ]
        )
    },
    {
      id: 'gear',
      title: 'Marcia inserita',
      unit: 'gear',
      size: 'compact',
      requiresCan: true,
      unavailableText: 'Dati assenti',
      getReadouts: (row, stats) => {
        if (!stats.hasCanData) return [];
        return [
          { text: row.gear === 0 ? '0 (N)' : String(row.gear), color: PALETTE.rose }
        ];
      },
      buildOption: ({ labels, series }) =>
        makeBaseOption(
          labels,
          [{ name: 'marcia', min: 0, max: 6, minInterval: 1 }],
          [{ name: 'Gear', data: series.gear, color: PALETTE.rose, step: 'end' }]
        )
    },
    {
      id: 'gnss',
      title: 'GNSS — Altitudine & Satelliti',
      unit: 'm / count',
      size: 'compact',
      requiresCan: false,
      getReadouts: (row, _stats, fmt) => [
        { text: `Alt ${fmt.num(row.altitude_m, 1)} m`, color: PALETTE.blue },
        { text: `Sat ${row.sats}`, color: PALETTE.amber }
      ],
      buildOption: ({ labels, series }) =>
        makeBaseOption(
          labels,
          [
            { name: 'm', color: PALETTE.blue },
            { name: 'sat', min: 0, minInterval: 1, color: PALETTE.amber }
          ],
          [
            { name: 'Altitudine', data: series.altitude_m, color: PALETTE.blue, yAxisIndex: 0 },
            { name: 'Satelliti', data: series.sats, color: PALETTE.amber, yAxisIndex: 1, step: 'end' }
          ]
        )
    }
  ];

  export const DIAGNOSTIC_CHARTS = [
    {
      id: 'yaw',
      title: 'Yaw (Euler Z)',
      unit: '',
      size: 'compact',
      requiresCan: false,
      getReadouts: (row, _stats, fmt) => [
        { text: `${fmt.signed(row.yaw_deg, 2)}°`, color: PALETTE.rose }
      ],
      buildOption: ({ labels, series }) =>
        makeBaseOption(
          labels,
          [{ name: '°', min: -180, max: 180 }],
          [{ name: 'Yaw', data: series.yaw_deg, color: PALETTE.rose, width: 1.25 }]
        )
    },
    {
      id: 'gpsFlags',
      title: 'Flag GNSS (valid / new)',
      unit: '',
      size: 'compact',
      requiresCan: false,
      getReadouts: (row) => [
        { text: `valid: ${row.gps_valid}`, color: PALETTE.teal },
        { text: `new: ${row.gps_new}`, color: PALETTE.blue }
      ],
      buildOption: ({ labels, series }) =>
        makeBaseOption(
          labels,
          [{ name: 'flag', min: 0, max: 1, minInterval: 1 }],
          [
            { name: 'gps_valid', data: series.gps_valid, color: PALETTE.teal, step: 'end' },
            { name: 'gps_new', data: series.gps_new, color: PALETTE.blue, step: 'end', width: 1.1 }
          ]
        )
    },
    {
      id: 'quat',
      title: 'Quaternioni (Game Rotation Vector)',
      unit: '',
      size: 'compact',
      spanFull: true,
      requiresCan: false,
      getReadouts: (row, _stats, fmt) => [
        { text: `r ${fmt.num(row.quat_r, 4)}`, color: PALETTE.qR },
        { text: `i ${fmt.num(row.quat_i, 4)}`, color: PALETTE.qI },
        { text: `j ${fmt.num(row.quat_j, 4)}`, color: PALETTE.qJ },
        { text: `k ${fmt.num(row.quat_k, 4)}`, color: PALETTE.qK }
      ],
      buildOption: ({ labels, series }) =>
        makeBaseOption(
          labels,
          [{ name: 'q', min: -1, max: 1 }],
          [
            { name: 'quat_r', data: series.quat_r, color: PALETTE.qR, width: 1.2 },
            { name: 'quat_i', data: series.quat_i, color: PALETTE.qI, width: 1.2 },
            { name: 'quat_j', data: series.quat_j, color: PALETTE.qJ, width: 1.2 },
            { name: 'quat_k', data: series.quat_k, color: PALETTE.qK, width: 1.2 }
          ]
        )
    }
  ];

  export const CHART_MAP = new Map(
    [...MAIN_CHARTS, ...DIAGNOSTIC_CHARTS].map((def) => [def.id, def])
  );
