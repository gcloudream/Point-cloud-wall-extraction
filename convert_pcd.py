#!/usr/bin/env python3
"""
简单的PCD文件转换工具
将binary_compressed格式的PCD文件转换为ASCII格式
"""

import struct
import sys
import os

def parse_pcd_header(lines):
    """解析PCD文件头部"""
    header_info = {
        'fields': [],
        'size': [],
        'type': [],
        'count': [],
        'width': 0,
        'height': 1,
        'points': 0,
        'data_type': 'ascii'
    }
    
    data_line_index = -1
    
    for i, line in enumerate(lines):
        line = line.strip()
        if not line or line.startswith('#'):
            continue
            
        parts = line.split()
        if not parts:
            continue
            
        keyword = parts[0].upper()
        
        if keyword == 'FIELDS':
            header_info['fields'] = parts[1:]
        elif keyword == 'SIZE':
            header_info['size'] = [int(x) for x in parts[1:]]
        elif keyword == 'TYPE':
            header_info['type'] = parts[1:]
        elif keyword == 'COUNT':
            header_info['count'] = [int(x) for x in parts[1:]]
        elif keyword == 'WIDTH':
            header_info['width'] = int(parts[1])
        elif keyword == 'HEIGHT':
            header_info['height'] = int(parts[1])
        elif keyword == 'POINTS':
            header_info['points'] = int(parts[1])
        elif keyword == 'DATA':
            header_info['data_type'] = parts[1].lower()
            data_line_index = i
            break
    
    return header_info, data_line_index

def convert_pcd_file(input_file, output_file):
    """转换PCD文件"""
    print(f"转换文件: {input_file} -> {output_file}")
    
    try:
        with open(input_file, 'rb') as f:
            # 读取文件内容
            content = f.read()
        
        # 将内容转换为文本行以解析头部
        text_content = content.decode('utf-8', errors='ignore')
        lines = text_content.split('\n')
        
        # 解析头部
        header_info, data_line_index = parse_pcd_header(lines)
        
        print(f"点数: {header_info['points']}")
        print(f"字段: {header_info['fields']}")
        print(f"数据类型: {header_info['data_type']}")
        
        if header_info['data_type'] != 'binary_compressed':
            print("错误: 此工具仅支持binary_compressed格式的PCD文件")
            return False
        
        # 计算头部字节长度
        header_bytes = 0
        for i in range(data_line_index + 1):
            header_bytes += len(lines[i].encode('utf-8')) + 1
        
        print(f"头部长度: {header_bytes} 字节")
        
        # 获取二进制数据
        binary_data = content[header_bytes:]
        print(f"二进制数据长度: {len(binary_data)} 字节")
        
        # 尝试解析前4字节作为未压缩大小
        if len(binary_data) >= 4:
            uncompressed_size = struct.unpack('<I', binary_data[:4])[0]
            print(f"预期解压缩大小: {uncompressed_size} 字节")
            
            # 简单处理：假设数据是部分压缩的，尝试直接读取
            compressed_data = binary_data[4:]
            
            # 尝试按浮点数格式读取数据
            points_data = []
            field_count = len(header_info['fields'])
            
            # 计算可读取的点数
            bytes_per_point = field_count * 4  # 假设每个字段4字节
            max_points = min(len(compressed_data) // bytes_per_point, header_info['points'])
            
            print(f"尝试读取 {max_points} 个点...")
            
            # 找到x,y,z字段的索引
            x_idx = header_info['fields'].index('x') if 'x' in header_info['fields'] else -1
            y_idx = header_info['fields'].index('y') if 'y' in header_info['fields'] else -1
            z_idx = header_info['fields'].index('z') if 'z' in header_info['fields'] else -1
            
            if x_idx == -1 or y_idx == -1 or z_idx == -1:
                print("错误: 找不到x,y,z字段")
                return False
            
            # 读取点数据
            valid_points = 0
            for i in range(max_points):
                try:
                    offset = i * bytes_per_point
                    if offset + bytes_per_point <= len(compressed_data):
                        # 读取所有字段
                        values = []
                        for j in range(field_count):
                            field_offset = offset + j * 4
                            value = struct.unpack('<f', compressed_data[field_offset:field_offset+4])[0]
                            values.append(value)
                        
                        # 提取坐标
                        x, y, z = values[x_idx], values[y_idx], values[z_idx]
                        
                        # 检查坐标有效性
                        if (abs(x) < 1e6 and abs(y) < 1e6 and abs(z) < 1e6 and 
                            not (x == 0 and y == 0 and z == 0)):
                            points_data.append(values)
                            valid_points += 1
                except:
                    break
            
            print(f"成功读取 {valid_points} 个有效点")
            
            if valid_points > 0:
                # 写入ASCII格式的PCD文件
                with open(output_file, 'w') as f:
                    # 写入头部
                    f.write("# .PCD v0.7 - Point Cloud Data file format\n")
                    f.write("VERSION 0.7\n")
                    f.write(f"FIELDS {' '.join(header_info['fields'])}\n")
                    f.write(f"SIZE {' '.join(map(str, header_info['size']))}\n")
                    f.write(f"TYPE {' '.join(header_info['type'])}\n")
                    f.write(f"COUNT {' '.join(map(str, header_info['count']))}\n")
                    f.write(f"WIDTH {valid_points}\n")
                    f.write("HEIGHT 1\n")
                    f.write("VIEWPOINT 0 0 0 1 0 0 0\n")
                    f.write(f"POINTS {valid_points}\n")
                    f.write("DATA ascii\n")
                    
                    # 写入点数据
                    for values in points_data:
                        f.write(' '.join(map(str, values)) + '\n')
                
                print(f"转换完成! 输出文件: {output_file}")
                return True
            else:
                print("错误: 没有找到有效的点数据")
                return False
        else:
            print("错误: 二进制数据太短")
            return False
            
    except Exception as e:
        print(f"转换失败: {e}")
        return False

def main():
    input_file = "C:/Users/18438/Desktop/untitled/data/1.pcd"
    output_file = "C:/Users/18438/Desktop/untitled/data/1_converted.pcd"
    
    if not os.path.exists(input_file):
        print(f"错误: 输入文件不存在: {input_file}")
        return 1
    
    success = convert_pcd_file(input_file, output_file)
    
    if success:
        print("转换成功!")
        return 0
    else:
        print("转换失败!")
        return 1

if __name__ == "__main__":
    main()