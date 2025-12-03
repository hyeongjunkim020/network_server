import React from 'react';
import { useNavigate } from 'react-router-dom';

/**
 * 페이지별 Error Boundary 클래스
 * 개별 페이지 에러를 격리하여 다른 페이지에 영향을 주지 않음
 */
class PageErrorBoundaryClass extends React.Component {
  constructor(props) {
    super(props);
    this.state = {
      hasError: false,
      error: null
    };
  }

  static getDerivedStateFromError(error) {
    return { hasError: true, error };
  }

  componentDidCatch(error, errorInfo) {
    console.error('Page Error:', error, errorInfo);
  }

  handleRetry = () => {
    this.setState({ hasError: false, error: null });
  };

  render() {
    if (this.state.hasError) {
      return (
        <div className="min-h-screen flex items-center justify-center bg-gray-900">
          <div className="text-center p-8 max-w-md">
            <div className="text-yellow-500 text-5xl mb-4">
              <svg className="w-20 h-20 mx-auto" fill="none" stroke="currentColor" viewBox="0 0 24 24">
                <path strokeLinecap="round" strokeLinejoin="round" strokeWidth={2} d="M12 8v4m0 4h.01M21 12a9 9 0 11-18 0 9 9 0 0118 0z" />
              </svg>
            </div>
            <h2 className="text-xl font-bold text-white mb-4">
              이 페이지에서 오류가 발생했습니다
            </h2>
            <p className="text-gray-400 mb-6">
              {this.state.error?.message || '페이지를 불러올 수 없습니다.'}
            </p>
            <div className="space-x-4">
              <button
                onClick={this.handleRetry}
                className="bg-blue-600 text-white px-6 py-2 rounded-lg hover:bg-blue-700 transition"
              >
                다시 시도
              </button>
              <button
                onClick={this.props.onGoBack}
                className="bg-gray-700 text-white px-6 py-2 rounded-lg hover:bg-gray-600 transition"
              >
                뒤로가기
              </button>
            </div>
          </div>
        </div>
      );
    }

    return this.props.children;
  }
}

/**
 * 함수형 래퍼 컴포넌트
 * useNavigate 훅 사용을 위해 클래스 컴포넌트를 래핑
 */
function PageErrorBoundary({ children }) {
  const navigate = useNavigate();

  return (
    <PageErrorBoundaryClass onGoBack={() => navigate(-1)}>
      {children}
    </PageErrorBoundaryClass>
  );
}

export default PageErrorBoundary;
