#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Repo Wiki to PDF Converter
将 repowiki 文件夹中的 Markdown 文件转换为 PDF
"""

import os
import sys
import glob
import subprocess
from pathlib import Path

def check_pandoc():
    """检查是否安装了 pandoc"""
    try:
        result = subprocess.run(['pandoc', '--version'], 
                              capture_output=True, text=True)
        if result.returncode == 0:
            print("✓ 检测到 pandoc")
            return True
    except FileNotFoundError:
        pass
    return False

def get_md_files(content_dir):
    """获取所有 Markdown 文件并按目录排序"""
    md_files = []
    
    # 定义文件顺序（根目录文件在前，子目录按字母顺序）
    root_files = [
        "快速开始指南.md",
        "核心模块详解.md"
    ]
    
    # 子目录顺序
    subdirs = [
        "项目概述",
        "系统架构设计",
        "硬件接口设计",
        "算法实现详解",
        "开发工具和环境",
        "测试和验证",
        "扩展和定制",
        "部署和维护"
    ]
    
    # 先添加根目录文件
    for fname in root_files:
        fpath = os.path.join(content_dir, fname)
        if os.path.exists(fpath):
            md_files.append(fpath)
    
    # 再添加子目录文件
    for subdir in subdirs:
        subdir_path = os.path.join(content_dir, subdir)
        if os.path.exists(subdir_path):
            # 先添加目录索引文件
            index_file = os.path.join(subdir_path, f"{subdir}.md")
            if os.path.exists(index_file):
                md_files.append(index_file)
            
            # 再添加其他文件
            for fpath in sorted(glob.glob(os.path.join(subdir_path, "*.md"))):
                if fpath != index_file:
                    md_files.append(fpath)
    
    return md_files

def merge_markdown_files(md_files, output_file):
    """合并所有 Markdown 文件"""
    print(f"\n正在合并 {len(md_files)} 个文件...")
    
    merged_content = []
    merged_content.append("% STM32H563_MPU6050 项目文档\n")
    merged_content.append("% STM32H563_MPU6050 Project\n")
    merged_content.append("% 2024\n\n")
    merged_content.append("---\n\n")
    
    for i, fpath in enumerate(md_files, 1):
        rel_path = os.path.relpath(fpath, os.path.dirname(output_file))
        print(f"  [{i}/{len(md_files)}] {os.path.basename(fpath)}")
        try:
            with open(fpath, 'r', encoding='utf-8') as f:
                content = f.read()
                # 调整图片路径
                rel_dir = os.path.dirname(rel_path).replace('\\', '/')
                if rel_dir and rel_dir != '.':
                    content = content.replace('](./', f']({rel_dir}/')
                merged_content.append(content)
                merged_content.append("\n\n\\newpage\n\n")  # 分页
        except Exception as e:
            print(f"    警告: 读取文件失败 - {e}")
    
    with open(output_file, 'w', encoding='utf-8') as f:
        f.write(''.join(merged_content))
    
    print(f"\n✓ 合并完成: {output_file}")
    return output_file

def convert_with_pandoc(md_file, pdf_file):
    """使用 pandoc 转换为 PDF"""
    print(f"\n使用 pandoc 转换...")
    
    cmd = [
        'pandoc',
        md_file,
        '-o', pdf_file,
        '--pdf-engine=xelatex',
        '-V', 'CJKmainfont=SimSun',
        '-V', 'geometry:margin=2cm',
        '--toc',
        '--toc-depth=3',
        '--highlight-style=tango'
    ]
    
    try:
        result = subprocess.run(cmd, capture_output=True, text=True)
        if result.returncode == 0:
            print(f"✓ PDF 生成成功: {pdf_file}")
            return True
        else:
            print(f"✗ pandoc 错误: {result.stderr}")
            return False
    except Exception as e:
        print(f"✗ 转换失败: {e}")
        return False

def convert_with_wkhtmltopdf(md_file, pdf_file):
    """使用 wkhtmltopdf 转换（先生成 HTML）"""
    print(f"\n使用 wkhtmltopdf 转换...")
    
    import markdown
    
    # 读取并转换 Markdown
    with open(md_file, 'r', encoding='utf-8') as f:
        md_content = f.read()
    
    html_content = markdown.markdown(
        md_content,
        extensions=['tables', 'fenced_code', 'toc', 'nl2br']
    )
    
    # 创建完整 HTML
    html_template = f"""<!DOCTYPE html>
<html>
<head>
    <meta charset="UTF-8">
    <style>
        @page {{ size: A4; margin: 2cm; }}
        body {{
            font-family: "Microsoft YaHei", "SimHei", sans-serif;
            font-size: 11pt;
            line-height: 1.6;
            color: #333;
            max-width: 800px;
            margin: 0 auto;
            padding: 20px;
        }}
        h1 {{
            font-size: 24pt;
            color: #2c3e50;
            border-bottom: 2px solid #3498db;
            padding-bottom: 10px;
            page-break-before: always;
        }}
        h1:first-of-type {{ page-break-before: avoid; }}
        h2 {{ font-size: 18pt; color: #34495e; margin-top: 30px; }}
        h3 {{ font-size: 14pt; color: #7f8c8d; }}
        code {{
            background-color: #f4f4f4;
            padding: 2px 6px;
            border-radius: 3px;
            font-family: Consolas, monospace;
            font-size: 10pt;
        }}
        pre {{
            background-color: #f8f8f8;
            padding: 15px;
            border-radius: 5px;
            overflow-x: auto;
            border-left: 4px solid #3498db;
            page-break-inside: avoid;
        }}
        pre code {{ background-color: transparent; padding: 0; }}
        table {{
            border-collapse: collapse;
            width: 100%;
            margin: 15px 0;
            page-break-inside: avoid;
        }}
        th, td {{ border: 1px solid #ddd; padding: 8px; text-align: left; }}
        th {{ background-color: #3498db; color: white; }}
        tr:nth-child(even) {{ background-color: #f9f9f9; }}
        blockquote {{
            border-left: 4px solid #3498db;
            margin: 15px 0;
            padding: 10px 20px;
            background-color: #f9f9f9;
        }}
        hr {{ border: none; border-top: 2px solid #3498db; margin: 30px 0; }}
        ul, ol {{ margin: 10px 0; padding-left: 30px; }}
        li {{ margin: 5px 0; }}
        .toc > ul {{ font-size: 10pt; }}
        .toc a {{ color: #3498db; text-decoration: none; }}
    </style>
</head>
<body>
    {html_content}
</body>
</html>"""
    
    # 保存 HTML
    html_file = md_file.replace('.md', '.html')
    with open(html_file, 'w', encoding='utf-8') as f:
        f.write(html_template)
    
    print(f"✓ HTML 文件已生成: {html_file}")
    
    # 尝试使用 wkhtmltopdf
    try:
        cmd = ['wkhtmltopdf', '--enable-local-file-access', html_file, pdf_file]
        result = subprocess.run(cmd, capture_output=True, text=True)
        if result.returncode == 0:
            print(f"✓ PDF 生成成功: {pdf_file}")
            return True
    except FileNotFoundError:
        print("  wkhtmltopdf 未安装")
    
    print(f"\n  HTML 文件已保存，您可以:")
    print(f"  1. 使用浏览器打开 HTML 文件并打印为 PDF")
    print(f"  2. 安装 wkhtmltopdf 后重新运行脚本")
    print(f"  3. 使用在线转换工具转换 HTML 文件")
    return False

def main():
    """主函数"""
    # 获取脚本所在目录
    script_dir = os.path.dirname(os.path.abspath(__file__))
    content_dir = os.path.join(script_dir, "zh", "content")
    output_dir = os.path.join(script_dir, "output")
    
    # 创建输出目录
    os.makedirs(output_dir, exist_ok=True)
    
    # 获取所有 Markdown 文件
    md_files = get_md_files(content_dir)
    if not md_files:
        print("✗ 未找到 Markdown 文件")
        sys.exit(1)
    
    print(f"\n找到 {len(md_files)} 个 Markdown 文件")
    
    # 合并文件
    merged_md = os.path.join(output_dir, "merged_wiki.md")
    merge_markdown_files(md_files, merged_md)
    
    # 转换为 PDF
    output_pdf = os.path.join(output_dir, "STM32H563_MPU6050_Wiki.pdf")
    
    # 检查可用的转换工具
    has_pandoc = check_pandoc()
    
    if has_pandoc:
        success = convert_with_pandoc(merged_md, output_pdf)
    else:
        print("\n  pandoc 未安装，尝试替代方案...")
        success = convert_with_wkhtmltopdf(merged_md, output_pdf)
    
    if success:
        print(f"\n{'='*50}")
        print("转换完成!")
        print(f"输出文件: {output_pdf}")
        print(f"{'='*50}")
    else:
        print("\n" + "="*50)
        print("PDF 转换未完成，但合并的 Markdown/HTML 文件已保存")
        print(f"输出目录: {output_dir}")
        print("="*50)

if __name__ == "__main__":
    main()
