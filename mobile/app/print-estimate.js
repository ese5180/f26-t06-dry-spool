import { useState } from 'react';
import { Icon } from './ui';

export default function PrintEstimate({grams, placeholder}) {
  const [rate, setRate] = useState('15');
  const perHour = Number(rate);
  const hasWeight = Number.isFinite(grams) && grams >= 0;
  const minutes = hasWeight && perHour > 0 ? Math.floor(60 * grams / perHour) : NaN;
  const valid = Number.isSafeInteger(minutes);
  const hours = Math.floor(minutes / 60);
  const rest = minutes % 60;
  const title = <dt><Icon name="hourglass" /><span>Estimated print time</span></dt>;

  return <div className="metric estimate-metric">
    {title}
    <dd>{hasWeight ? <details className="print-estimate">
      <summary>
        {valid ? <span className="estimate-duration">
          {hours > 0 && <span>{hours} <small>h</small></span>}
          {(rest > 0 || !hours) && <span>{minutes === 0 && grams > 0 ? '<1' : rest} <small>min</small></span>}
        </span> : <span className="missing-reading">Enter a rate</span>}
        <span className="estimate-rate">{valid ? 'at ' + perHour + ' g/h' : 'Adjust usage'} <Icon name="chevron" /></span>
      </summary>
      <label>Assumed usage (g/h)
        <input type="number" min="0" step="any" inputMode="decimal" value={rate}
          onChange={event => setRate(event.target.value)} />
      </label>
    </details> : <span className="missing-reading">{placeholder}</span>}</dd>
  </div>;
}
