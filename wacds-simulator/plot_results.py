import os
import csv
import numpy as np
import matplotlib.pyplot as plt

def set_plot_style():
    plt.style.use('seaborn-v0_8-whitegrid' if 'seaborn-v0_8-whitegrid' in plt.style.available else 'default')
    plt.rcParams['font.sans-serif'] = 'DejaVu Sans'
    plt.rcParams['font.size'] = 11
    plt.rcParams['axes.titlesize'] = 13
    plt.rcParams['axes.labelsize'] = 11
    plt.rcParams['legend.fontsize'] = 10
    plt.rcParams['figure.titlesize'] = 14

def read_metrics_csv(path):
    rows = []
    with open(path, mode='r', encoding='utf-8') as f:
        reader = csv.DictReader(f)
        for r in reader:
            rows.append(r)
    return rows

def read_tasks_csv(path):
    turnarounds = []
    lc_turnarounds = []
    with open(path, mode='r', encoding='utf-8') as f:
        reader = csv.DictReader(f)
        for r in reader:
            t = float(r['TurnaroundTime_ms'])
            turnarounds.append(t)
            if r['TrueClass'] == 'LATENCY_CRITICAL':
                lc_turnarounds.append(t)
    return np.array(turnarounds), np.array(lc_turnarounds)

def read_timeseries_csv(path):
    timestamps, cpu_utils, disk_utils, cpu_qs, disk_qs = [], [], [], [], []
    with open(path, mode='r', encoding='utf-8') as f:
        reader = csv.DictReader(f)
        for r in reader:
            timestamps.append(float(r['Timestamp_ms']))
            cpu_utils.append(float(r['CPU_Util']))
            disk_utils.append(float(r['Disk_Util']))
            cpu_qs.append(int(r['CPU_Queue']))
            disk_qs.append(int(r['Disk_Queue']))
    return (np.array(timestamps), np.array(cpu_utils), np.array(disk_utils),
            np.array(cpu_qs), np.array(disk_qs))

def plot_tail_latency_comparison(metrics_rows, output_path="results/latency_comparison.png"):
    fig, ax = plt.subplots(figsize=(9, 5.5), dpi=300)
    
    categories = ['Overall Avg', 'Overall p95', 'Overall p99', 'LC (Microservice) Avg', 'LC p99 Tail']
    
    baseline = next(r for r in metrics_rows if 'Baseline' in r['Scheduler'])
    wacds = next(r for r in metrics_rows if 'WACDS' in r['Scheduler'])
    
    b_vals = [
        float(baseline['AvgTurnaround_ms']), float(baseline['p95_Turn_ms']), float(baseline['p99_Turn_ms']),
        float(baseline['LCAvg_Turn_ms']), float(baseline['LCP99_Turn_ms'])
    ]
    w_vals = [
        float(wacds['AvgTurnaround_ms']), float(wacds['p95_Turn_ms']), float(wacds['p99_Turn_ms']),
        float(wacds['LCAvg_Turn_ms']), float(wacds['LCP99_Turn_ms'])
    ]
    
    x = np.arange(len(categories))
    width = 0.35
    
    rects1 = ax.bar(x - width/2, b_vals, width, label='Baseline (CFS + FIFO)', color='#e74c3c', alpha=0.9, edgecolor='black', linewidth=0.8)
    rects2 = ax.bar(x + width/2, w_vals, width, label='WACDS (Proposed Framework)', color='#2ecc71', alpha=0.9, edgecolor='black', linewidth=0.8)
    
    ax.set_ylabel('Latency / Turnaround Time (ms)')
    ax.set_title('End-to-End Latency & Tail Response Comparison (Lower is Better)')
    ax.set_xticks(x)
    ax.set_xticklabels(categories, rotation=10, ha='right')
    ax.legend(frameon=True, loc='upper left')
    
    for rect in rects1:
        h = rect.get_height()
        ax.annotate(f'{h:.1f}', xy=(rect.get_x() + rect.get_width() / 2, h),
                    xytext=(0, 3), textcoords="offset points", ha='center', va='bottom', fontsize=9)
    for rect in rects2:
        h = rect.get_height()
        ax.annotate(f'{h:.1f}', xy=(rect.get_x() + rect.get_width() / 2, h),
                    xytext=(0, 3), textcoords="offset points", ha='center', va='bottom', fontsize=9, fontweight='bold')
        
    plt.tight_layout()
    plt.savefig(output_path)
    plt.close()
    print(f"[+] Saved: {output_path}")

def plot_cdf(b_turns, b_lc, w_turns, w_lc, output_path="results/latency_cdf.png"):
    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(13, 5), dpi=300)
    
    # 1. Overall CDF
    b_turns_sorted = np.sort(b_turns)
    w_turns_sorted = np.sort(w_turns)
    b_cdf = np.arange(1, len(b_turns_sorted) + 1) / len(b_turns_sorted)
    w_cdf = np.arange(1, len(w_turns_sorted) + 1) / len(w_turns_sorted)
    
    ax1.plot(b_turns_sorted, b_cdf, label='Baseline (CFS + FIFO)', color='#e74c3c', linewidth=2.2, linestyle='--')
    ax1.plot(w_turns_sorted, w_cdf, label='WACDS (Coordinated)', color='#2ecc71', linewidth=2.4)
    ax1.axhline(0.99, color='gray', linestyle=':', alpha=0.7, label='p99 threshold')
    ax1.set_xlabel('End-to-End Turnaround Time (ms)')
    ax1.set_ylabel('Cumulative Probability (CDF)')
    ax1.set_title('All Workloads Cumulative Distribution')
    ax1.grid(True, linestyle='--', alpha=0.6)
    ax1.legend(loc='lower right')
    
    # 2. Latency-Critical CDF only
    b_lc_sorted = np.sort(b_lc)
    w_lc_sorted = np.sort(w_lc)
    b_lc_cdf = np.arange(1, len(b_lc_sorted) + 1) / len(b_lc_sorted)
    w_lc_cdf = np.arange(1, len(w_lc_sorted) + 1) / len(w_lc_sorted)
    
    ax2.plot(b_lc_sorted, b_lc_cdf, label='Baseline', color='#e74c3c', linewidth=2.2, linestyle='--')
    ax2.plot(w_lc_sorted, w_lc_cdf, label='WACDS', color='#2ecc71', linewidth=2.4)
    ax2.axhline(0.99, color='gray', linestyle=':', alpha=0.7)
    ax2.set_xlabel('Latency-Critical Request Latency (ms)')
    ax2.set_ylabel('Cumulative Probability (CDF)')
    ax2.set_title('Microservice / SLA Tail Latency CDF')
    ax2.grid(True, linestyle='--', alpha=0.6)
    ax2.legend(loc='lower right')
    
    plt.tight_layout()
    plt.savefig(output_path)
    plt.close()
    print(f"[+] Saved: {output_path}")

def plot_timeline(b_time, w_time, output_path="results/timeline_analysis.png"):
    fig, (ax1, ax2) = plt.subplots(2, 1, figsize=(12, 6.5), dpi=300, sharex=True)
    
    b_ts, b_cpu, b_disk, b_cq, b_dq = b_time
    w_ts, w_cpu, w_disk, w_cq, w_dq = w_time
    
    # CPU Utilization
    ax1.plot(b_ts, b_cpu, label='Baseline CPU Util %', color='#e74c3c', alpha=0.7, linewidth=1.5)
    ax1.plot(w_ts, w_cpu, label='WACDS CPU Util %', color='#2ecc71', alpha=0.85, linewidth=1.6)
    ax1.set_ylabel('CPU Utilization (%)')
    ax1.set_title('Dynamic Resource Utilization Over Time')
    ax1.legend(loc='upper right')
    ax1.grid(True, linestyle='--', alpha=0.5)
    
    # Queue Depths
    ax2.plot(b_ts, b_dq, label='Baseline Disk Queue Depth', color='#e67e22', alpha=0.7, linewidth=1.5)
    ax2.plot(w_ts, w_dq, label='WACDS Disk Queue Depth', color='#3498db', alpha=0.85, linewidth=1.6)
    ax2.set_xlabel('Simulation Time (ms)')
    ax2.set_ylabel('Pending Disk Requests')
    ax2.set_title('Storage Queue Pressure & Backpressure Throttling Dynamics')
    ax2.legend(loc='upper right')
    ax2.grid(True, linestyle='--', alpha=0.5)
    
    plt.tight_layout()
    plt.savefig(output_path)
    plt.close()
    print(f"[+] Saved: {output_path}")

def main():
    set_plot_style()
    os.makedirs("results", exist_ok=True)
    
    metrics = read_metrics_csv("results/metrics_comparison.csv")
    b_turns, b_lc = read_tasks_csv("results/task_details_baseline.csv")
    w_turns, w_lc = read_tasks_csv("results/task_details_wacds.csv")
    b_time = read_timeseries_csv("results/time_series_baseline.csv")
    w_time = read_timeseries_csv("results/time_series_wacds.csv")
    
    plot_tail_latency_comparison(metrics)
    plot_cdf(b_turns, b_lc, w_turns, w_lc)
    plot_timeline(b_time, w_time)
    print("[+] All benchmark charts plotted successfully in 'results/' directory!")

if __name__ == "__main__":
    main()
